#pragma once
#include "asset_codecs.h"
#include "runtime_api.h"
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <tuple>
#include <vector>
namespace shinki {
namespace fs = std::filesystem;
using Buffer = std::vector<uint8_t>;
using namespace mahoyo::assets;
inline Bytes view(const Buffer &b) { return {b.data(), b.size()}; }
inline Buffer read(std::ifstream &f, uint64_t at, uint64_t n) {
  if (n > 256u * 1024 * 1024)
    throw std::runtime_error("resource too large");
  Buffer b(n);
  if (!f.seekg(at).read((char *)b.data(), n))
    throw std::runtime_error("short read");
  return b;
}
inline std::string lower(std::string s) {
  for (auto &c : s)
    if (c >= 'A' && c <= 'Z')
      c += 'a' - 'A';
  return s;
}
struct Bank {
  std::map<std::string, std::string> baseImage;
  struct Ref {
    fs::path file;
    uint64_t offset, size;
  };
  std::map<std::string, Ref> index;
  Buffer get(const std::string &key) const {
    auto &r = index.at(lower(key));
    std::ifstream f(r.file, std::ios::binary);
    return read(f, r.offset, r.size);
  }
  explicit Bank(const fs::path &root) {
    for (auto &e : fs::directory_iterator(root)) {
      if (!e.is_regular_file() || e.is_symlink() ||
          lower(e.path().extension().string()) != ".hfa")
        continue;
      std::ifstream f(e.path(), std::ios::binary);
      auto head = read(f, 0, 16);
      uint32_t n = 0;
      std::memcpy(&n, head.data() + 12, 4);
      if (n > 524288)
        throw std::runtime_error("HFA count");
      auto idx = read(f, 0, 16 + 128ull * n);
      for (auto &item : hfaIndex(view(idx), e.file_size())) {
        auto key = lower(item.name);
        index[key] = Ref{e.path(), item.offset, item.length};
      }
    }
    for (auto key : {"1_0.chs", "start_script.chs", "script_text_zc.ctd",
                     "script_text_ja.ctd", "archive.chs", "teatime1.chs"})
      if (!index.count(key))
        throw std::runtime_error("Missing Mahoyo resource");
  }
  std::string revision() const {
    std::map<fs::path, uint64_t> files;
    for (auto &[key, r] : index)
      files.emplace(r.file, 0);
    std::ostringstream out;
    out << "steam11-v2\n";
    for (auto &[file, unused] : files)
      out << file.filename().u8string() << " " << fs::file_size(file) << " "
          << static_cast<int64_t>(
                 fs::last_write_time(file).time_since_epoch().count())
          << "\n";
    return out.str();
  }
  void prepare(const fs::path &dst) const {
    // Read adjacent records together on rotational and removable drives.
    std::vector<std::pair<std::string, Ref>> ordered(index.begin(),
                                                     index.end());
    std::sort(ordered.begin(), ordered.end(), [](const auto &a, const auto &b) {
      return std::tie(a.second.file, a.second.offset) <
             std::tie(b.second.file, b.second.offset);
    });
    for (auto d : {"scripts", "text", "meta"})
      fs::create_directories(dst / d);
    auto rev = revision();
    auto marker = dst / "meta" / "revision.txt";
    std::ifstream stamp(marker, std::ios::binary);
    if (stamp && fs::file_size(marker) == rev.size() &&
        std::string(std::istreambuf_iterator<char>(stamp), {}) == rev &&
        fs::is_regular_file(dst / "meta/image-dimensions.tsv") &&
        fs::is_regular_file(dst / "meta/audio-loop-map.tsv") &&
        std::all_of(index.begin(), index.end(), [&](auto &item) {
          auto ext = fs::path(item.first).extension();
          return (ext != ".chs" && ext != ".ctd") ||
                 fs::is_regular_file(
                     dst / (ext == ".chs" ? "scripts" : "text") / item.first);
        }))
      return;
    stamp.close();
    std::ofstream commit(marker, std::ios::binary | std::ios::trunc);
    std::ofstream dims(dst / "meta/image-dimensions.tsv", std::ios::binary);
    dims << "WOH_IMAGE_DIMENSIONS1\n";
    std::map<fs::path, std::ifstream> handles;
    for (auto &[key, r] : ordered) {
      auto ext = fs::path(key).extension();
      if (ext != ".mzp" && ext != ".cbg")
        continue;
      auto &f =
          handles.try_emplace(r.file, r.file, std::ios::binary).first->second;
      if (r.size < 24)
        throw std::runtime_error("short image");
      auto h = read(f, r.offset, 24);
      auto u16 = [&](size_t i) {
        return int(h.at(i)) + (int(h.at(i + 1)) << 8);
      };
      int w = u16(16), height = u16(20);
      if (ext == ".mzp") {
        if (memcmp(h.data(), "mrgd00", 6))
          throw std::runtime_error("bad mzp " + key);
        uint64_t off = 8 + 8 * u16(6) + 2048 * u16(8) + u16(10);
        if (off + 16 > r.size)
          throw std::runtime_error("missing descriptor");
        h = read(f, r.offset + off, 16);
        w = u16(0) - 2 * h[15] * (u16(8) - 1);
        height = u16(2) - 2 * h[15] * (u16(10) - 1);
      }
      if (w <= 0 || height <= 0)
        throw std::runtime_error("invalid size " + key);
      dims << key << '\t' << w << '\t' << height << '\n';
    }
    std::ofstream loops(dst / "meta/audio-loop-map.tsv");
    for (auto &[key, r] : ordered)
      if (fs::path(key).extension() == ".hw") {
        auto &f =
            handles.try_emplace(r.file, r.file, std::ios::binary).first->second;
        if (r.size < 64)
          throw std::runtime_error("Short HW");
        auto h = read(f, r.offset, 64);
        auto number = [&](int i) {
          uint32_t v;
          std::memcpy(&v, h.data() + i, 4);
          return v;
        };
        if (number(0) != 64 || number(8) != r.size - 64)
          throw std::runtime_error("Invalid HW");
        loops << key;
        for (int i = 12; i <= 32; i += 4)
          loops << '\t' << number(i);
        loops << '\n';
      }
    if (!loops)
      throw std::runtime_error("Audio metadata");
    if (!dims)
      throw std::runtime_error("dimensions write failed");
    for (auto &[key, r] : ordered) {
      auto ext = fs::path(key).extension();
      if (ext != ".chs" && ext != ".ctd")
        continue;
      auto decoded = decodeLenzu(view(get(key)));
      auto file = dst / (ext == ".chs" ? "scripts" : "text") / key;
      if (fs::is_symlink(file) ||
          !std::ofstream(file, std::ios::binary)
               .write((char *)decoded.data(), decoded.size()))
        throw std::runtime_error("cache write failed");
    }
    loops.close();
    dims.close();
    if (!loops || !dims || !(commit << rev))
      throw std::runtime_error("Steam cache commit");
  }
};
} // namespace shinki
