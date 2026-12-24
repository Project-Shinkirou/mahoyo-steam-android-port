auto row = [&](std::string text, int x, int y, int size, int w = 1500) {
  lines.push_back(
      {{"text", text}, {"x", x}, {"y", y}, {"fontSize", size}, {"w", w}});
};
if (scene["modal"].is_object()) {
  shade();
  lines = J::array();
  const char *labels[][3] = {{"保存", "标题", "继续"},
                             {"儲存", "標題", "繼續"},
                             {"セーブ", "タイトル", "次へ"},
                             {"Save", "Title", "Next"}};
  auto &menu = labels[suffix == "zc"   ? 0
                      : suffix == "zt" ? 1
                      : suffix == "ja" ? 2
                                       : 3];
  for (int i = 0; i < 3; i++)
    row(menu[i], 380 + i * 480, 505, 52, 360);
} else if (settings) {
  shade();
  lines = J::array();
  row("Language", 550, 190, 55);
  int i = 0;
  for (auto label : {"简体中文", "繁體中文", "日本語", "English"})
    row(label, 550, 310 + 90 * i++, 48);
} else if (scene["scene"] == "history") {
  shade();
  lines = J::array();
  auto &records = scene["history"];
  int end = std::max(0, int(records.size()) - historyOffset),
      start = std::max(0, end - 8);
  for (int i = start; i < end; i++)
    row(records[i].value("text", ""), 190, 90 + (i - start) * 115, 35);
} else if (scene["choice"].is_object() &&
           scene["choice"]["profile"] == "text161") {
  shade();
  lines = J::array();
  int i = 0;
  for (auto &item : scene["choice"]["items"]) {
    if (item.value("enabled", false))
      row(std::to_string(i + 1) + ". " + item.value("label", ""), 240,
          170 + i * 90, 43);
    i++;
  }
}
if (!scene.value("notice", "").empty())
  row(scene["notice"], 140, 980, 30);
