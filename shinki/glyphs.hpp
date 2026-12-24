#pragma once
#include "bank.hpp"
#include <cstdio>
namespace shinki {
// Steam FontXX0001 has no coordinate rows. Each 1024-square page has
// 14 x 7 normal glyphs above the corresponding bold glyphs.
struct Glyphs {
  struct Cell {
    std::string page;
    unsigned x, y, w, h;
  };
  std::map<uint32_t, Cell> cells;
  void load(const Bank &bank, const std::string &lang) {
    auto prefix = "font0" + std::to_string(lang == "ja"   ? 0
                                           : lang == "en" ? 1
                                           : lang == "zc" ? 2
                                                          : 3);
    for (bool fixed : {false, true}) {
      auto raw = decodeLenzu(
          view(bank.get(prefix + (fixed ? "0001.ccit" : "0000.ccit"))));
      auto word = [&](size_t i) {
        if (i >= raw.size() / 4)
          throw std::runtime_error("CCIT offset");
        uint32_t v;
        std::memcpy(&v, raw.data() + 4 * i, 4);
        return v;
      };
      size_t n = word(0);
      if (n > 65536 || word(1) != 8)
        throw std::runtime_error("CCIT table");
      auto m = word(2 + 2 * n);
      if (m && (m > 65536 || word(3 + 2 * n) != 20))
        throw std::runtime_error("CCIT metrics");
      for (size_t i = 0; i < n; i++) {
        auto key = word(2 + 2 * i), id = word(3 + 2 * i);
        uint32_t page, x, y, w, h;
        char number[16];
        if (m) {
          if (id >= m)
            throw std::runtime_error("CCIT index");
          size_t j = 4 + 2 * n + 5 * id;
          page = word(j);
          x = word(j + 1);
          y = word(j + 2);
          w = word(j + 3);
          h = word(j + 4);
          snprintf(number, sizeof(number), "h%02u", page);
        } else {
          page = id / 98;
          x = (id % 14) * 73;
          y = ((id % 98) / 14) * 73;
          w = h = 73;
          snprintf(number, sizeof(number), "%03u", page);
        }
        std::string file = "font_" + lang + "_" + number + ".mzp";
        if (bank.index.count(file) && w && h && w <= 1024 && h <= 1024 &&
            x <= 1024 - w && y <= 1024 - h)
          cells[key] = {file, x, y, w, h};
      }
    }
  }
};
} // namespace shinki
