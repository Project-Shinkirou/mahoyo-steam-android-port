#pragma once
// Version-specific, read-only Steam 1.1 resource tables. See upstream
// SteamMetadata.java.
#include "bank.hpp"
#include <iomanip>
#include <set>
namespace shinki {
inline void tables(const fs::path &game, const fs::path &dst, Bank &bank) {
  std::ifstream in(game / "WoH.exe", std::ios::binary);
  if (!in || fs::file_size(game / "WoH.exe") != 6237464)
    throw std::runtime_error("Expected Steam 1.1 WoH.exe");
  auto data = read(in, 0, 6237464);
  auto u = [&](size_t rva, int width) {
    if (rva < 0x1f4000 || rva + width > data.size() + 0x1800)
      throw std::runtime_error("Resource table range");
    uint64_t v = 0;
    for (int i = width - 1; i >= 0; --i)
      v = v * 256 + data.at(rva - 0x1800 + i);
    return v;
  };
  auto name = [&](uint64_t ptr, int width) {
    if (ptr < 0x1401f4000ull || ptr >= 0x1402da000ull)
      throw std::runtime_error("Unsupported Steam resource table");
    std::string out;
    for (int i = 0; i < 128; ++i) {
      auto c = u(ptr - 0x140000000ull + i * width, width);
      if (!c)
        return lower(out);
      if (c <= 32 || c > 126 || c == '/' || c == '\\' || c == ':')
        throw std::runtime_error("Invalid resource name");
      out += char(c);
    }
    throw std::runtime_error("Long resource name");
  };
  std::ofstream layouts(dst / "meta/image-layout.tsv"),
      origins(dst / "meta/image-origins.tsv"),
      exact(dst / "meta/native-exact-layouts.tsv");
  exact << "WOHEXACTLAYOUTS1 "
           "1a9bdcf53a9e6ff181c9312d1c9186cf97bee2db873e39f29ad6b81c1b8b540b "
           "10821\n";
  std::set<std::string> names;
  int rows = 0;
  for (int i = 0; i < 10856; i++) {
    int offset = 0x2f5308 + 72 * i;
    auto p = u(offset, 8), q = u(offset + 8, 8);
    if (!p && !q)
      continue;
    auto primary = name(p, 1), key = q ? name(q, 1) : primary;
    if (key.size() < 5 || !bank.index.count(key) || !bank.index.count(primary))
      throw std::runtime_error("Invalid layout " + key);
    names.insert(key);
    if (q)
      bank.baseImage[key] = primary;
    auto stem = key.substr(0, key.size() - 4);
    int w = u(offset + 36, 2), h = u(offset + 38, 2),
        x = int32_t(u(offset + 44, 4)), y = int32_t(u(offset + 48, 4));
    if (i <= 2490 || (i >= 6819 && i <= 10820)) {
      layouts << stem << ' ' << w << ' ' << h << '\n';
      origins << stem << ' ' << x << ' ' << y << '\n';
    }
    exact << stem << ' ' << w << ' ' << h << ' ' << x << ' ' << y << '\n';
    ++rows;
  }
  if (rows != 10821 || !exact || !origins || !layouts)
    throw std::runtime_error("Steam layout table");
  // Mirrors the sorted inventory emitted by upstream SteamMetadata.layouts.
  // The VM consults this set before attempting a nonexistent composite variant.
  if (names.size() != 10821)
    throw std::runtime_error("Duplicate layout key");
  std::string body;
  for (auto &key : names)
    body += key + "\n";
  uint64_t hash = 14695981039346656037ull;
  for (unsigned char c : body) {
    hash ^= c;
    hash *= 1099511628211ull;
  }
  std::ofstream inventory(dst / "meta/native-image-resources.tsv",
                          std::ios::binary);
  inventory << "WOH_NATIVE_IMAGES1 " << names.size() << " " << std::hex
            << std::setw(16) << std::setfill('0') << hash << "\n"
            << body;
  if (!inventory)
    throw std::runtime_error("Image inventory write failed");
  std::ofstream wik(dst / "meta/wik-choice-layout.tsv");
  wik << "# WIKCHOICELAYOUT1 canvas=1920x1080 units=parent-canvas-pixels "
         "sourceUnits=source-pixels initialFocus=-1 monoState=0 colorState=1\n";
  for (int i = 0; i < 14; i++) {
    int off = 0x2846a0 + i * 20;
    int x = int32_t(u(off, 4)), y = int32_t(u(off + 4, 4)),
        w = int32_t(u(off + 8, 4)), h = int32_t(u(off + 12, 4)),
        z = int32_t(u(off + 16, 4));
    auto stem =
        std::string("wik_sel") + (i < 10 ? "0" : "") + std::to_string(i);
    wik << i << " " << stem << "_mono.mzp " << stem << ".mzp " << x << " " << y
        << " " << w << " " << h << " " << z << " 1 1 0 0 " << w << " " << h
        << "\n";
  }
  if (!wik)
    throw std::runtime_error("Choice table write");
  for (bool music : {true, false}) {
    std::ofstream out(dst / "meta" / (music ? "music-map.tsv" : "mask-map.tsv"),
                      std::ios::binary);
    for (int i = 1; i < (music ? 66 : 15); i++) {
      auto p = u((music ? 0x5806d0 : 0x5805e0) + 8 * i, 8);
      if (!p)
        continue;
      auto key = name(p, 2);
      if (!bank.index.count(key))
        throw std::runtime_error("Missing " + key);
      out << i << '\t' << key << '\n';
    }
    if (!out)
      throw std::runtime_error("Metadata write failed");
  }
  // Steam 1.1 has exactly one zero timestamp at the start of each clip.
  std::vector<int> start;
  auto at = [](int i) { return 0x3c68a0 + 64 * i; };
  for (int i = 0; i < 28141; i++)
    if (!u(at(i), 4))
      start.push_back(i);
  if (start.size() != 8372)
    throw std::runtime_error("Unknown Steam effect layout");
  start.push_back(28141);
  std::ofstream fx(dst / "meta/effects.tsv"),
      window(dst / "meta/effects-window.tsv"),
      props(dst / "meta/effects-properties.tsv");
  for (int id = 1; id <= 8372; id++) {
    if (id == 5714)
      continue;
    int first = start[id - 1], end = start[id];
    auto duration = u(at(end - 1), 4);
    auto mask = u(0x26cae0 + id * 8, 8);
    for (int i = first; i < end; i++) {
      auto s = [&](int offset) { return int16_t(u(at(i) + offset, 2)); };
      fx << id << ' ' << u(at(i), 4);
      for (int off : {8, 10, 12, 24, 26})
        fx << ' ' << s(off);
      fx << ' ' << int32_t(u(at(i) + 20, 4)) << ' ' << s(4) << ' ' << s(6)
         << " 0 " << duration << '\n';
      for (auto stream : {&window, &props})
        *stream << id << ' ' << i - first << ' ' << i << " 0x" << std::hex
                << mask << std::dec;
      for (int off = 28; off <= 38; off += 2)
        window << ' ' << s(off);
      window << '\n';
      props << ' ' << s(14) << ' ' << s(16);
      for (int off = 40; off <= 60; off += 2)
        props << ' ' << s(off);
      props << '\n';
    }
  }
  if (!fx || !window || !props)
    throw std::runtime_error("Steam effects write failed");
}
} // namespace shinki
