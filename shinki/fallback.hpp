#pragma once
#include "bank.hpp"
#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif
extern "C" int mahoyo_glyph(const uint8_t *, size_t, uint32_t, uint8_t *);
namespace shinki {
inline fs::path fontDirectory() {
#ifdef _WIN32
  HMODULE module{};
  wchar_t path[32768];
  if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                              GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                          reinterpret_cast<LPCWSTR>(&fontDirectory), &module) ||
      !GetModuleFileNameW(module, path, 32768))
    throw std::runtime_error("Core location");
  return fs::path(path).parent_path();
#else
  Dl_info info{};
  if (!dladdr((void *)&fontDirectory, &info))
    throw std::runtime_error("Core location");
#ifdef MAHOYO_CORE_RESOURCES
  return fs::path(info.dli_fname).parent_path() / "Resources";
#else
  return fs::path(info.dli_fname).parent_path();
#endif
#endif
}
inline Buffer fontData(const fs::path &p) {
  if (!p.is_absolute() || !fs::is_regular_file(p) ||
      fs::file_size(p) > 64u * 1024 * 1024)
    throw std::runtime_error("Unsupported fallback font");
  std::ifstream in(p, std::ios::binary);
  auto data = read(in, 0, fs::file_size(p));
  if (mahoyo_glyph(data.data(), data.size(), 0, nullptr) != 1)
    throw std::runtime_error("Invalid font");
  return data;
}
struct Fallback {
  Buffer user, sc, jp;
  void draw(Draw &gpu, uint32_t cp, const std::string &locale, int x, int y,
            int size, float alpha) {
    if (cp <= 32 || cp == 0x3000)
      return;
    std::string key = "#glyph-" + locale + "-" + std::to_string(cp);
    if (!gpu.images.count(key)) {
      Buffer bitmap(64 * 64 * 4);
      auto raster = [&](Buffer &font) {
        return !font.empty() &&
               mahoyo_glyph(font.data(), font.size(), cp, bitmap.data()) == 1;
      };
      auto noto = [&](bool japanese) {
        auto &font = japanese ? jp : sc;
        if (font.empty())
          font = fontData(fontDirectory() / (japanese
                                                 ? "NotoSansJP-Variable.ttf"
                                                 : "NotoSansSC-Variable.ttf"));
        return raster(font);
      };
      if (!raster(user) && !noto(locale == "ja") && !noto(locale != "ja"))
        return;
      auto &t = gpu.images[key];
      t.w = t.h = 64;
      t.data.upload(
          gles::RgbaFrame{bitmap.data(), bitmap.size(), 256, 64, 64, 0, 0}, 0);
      gpu.bytes += bitmap.size();
    }
    auto &t = gpu.images.at(key);
    gpu.sprite(t.data.id(), 64, 64, x, y - size, size, size, alpha);
  }
};
} // namespace shinki
