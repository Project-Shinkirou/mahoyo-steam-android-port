bool regionEvent(const ShinkiEmuInputEvent &event) {
  auto &r = scene["inputRegion"];
  if (!r.is_object() || !r.value("active", false))
    return false;
  if ((event.kind == 3 && event.button == 1) ||
      (event.kind == 1 && str(event.physical_key) == "Space") ||
      event.kind == 6) {
    auto identity = r.at("generation").get<std::string>() + " " +
                    r.at("trigger").get<std::string>() + " " +
                    r.at("epoch").get<std::string>();
    if (event.kind == 6)
      cmd("inputCancel", identity);
    else
      cmd("inputPointer", identity + (event.pressed ? " 1 1" : " 0 1"));
  }
  return true;
}
void toggleHistory() {
  if (scene["scene"] == "history" || scene["scene"] == "play") {
    historyOffset = 0;
    cmd("history");
  }
}
void select(size_t item) {
  auto choice = scene["choice"];
  if (!choice.is_object() || item >= choice["items"].size())
    return;
  auto opt = choice["items"][item];
  if (!opt.value("enabled", false))
    return;
  cmd("choiceSelect",
      choice["revision"].get<std::string>() + " " + opt["ordinal"].dump());
}
void tea(const char *action) {
  const auto modal = scene["modal"];
  if (!modal.is_object() || modal["phase"] != "ready")
    return;
  if (std::string(action) == "save") {
    cmd("save", std::to_string(slot));
    return;
  }
  cmd("modalAction",
      modal["id"].dump() + " " + modal["revision"].dump() + " " + action);
}
void point(double x, double y) {
  if (scene["modal"].is_object()) {
    if (y >= 425 && y < 635 && x >= 240 && x < 1680) {
      const char *actions[] = {"save", "title", "next"};
      tea(actions[int((x - 240) / 480)]);
    }
    return;
  }

  if (settings) {
    if (x >= 530 && x < 1390 && y >= 310 && y < 670) {
      int i = int((y - 310) / 90);
      static const char *locales[] = {"zh-Hans", "zh-Hant", "ja", "en"};
      static const char *suffixes[] = {"zc", "zt", "ja", "en"};
      Glyphs fresh;
      fresh.load(bank, suffixes[i]);
      cmd("language", locales[i]);
      suffix = suffixes[i];
      glyphs = std::move(fresh);
    }
    settings = false;
    return;
  }
  if (scene["choice"].is_object()) {
    auto &items = scene["choice"]["items"];
    int best = -1, priority = -1;
    for (size_t j = 0; j < items.size(); j++) {
      auto &item = items[j];
      double left = item.value("x", 220.),
             top = item.value("y", 170. + j * 90.);
      if (item.value("enabled", false) && x >= left &&
          x < left + item.value("width", 1480.) && y >= top &&
          y < top + item.value("height", 85.) &&
          item.value("priority", 0) > priority) {
        best = int(j);
        priority = item.value("priority", 0);
      }
    }
    if (best >= 0)
      select(best);
    return;
  }
  std::string action;
  for (auto &a : scene["actions"]) {
    double left = a["x"], top = a["y"];
    if (x >= left && y >= top && x < left + a["w"].get<double>() &&
        y < top + a["h"].get<double>()) {
      action = a["id"];
      break;
    }
  }
  if (action == "settings") {
    settings = true;
    return;
  }
  if (action == "load")
    cmd("load", std::to_string(slot));
  else if (!action.empty())
    cmd("action", action);
  else if (scene["scene"] != "title")
    cmd("advance");
}
