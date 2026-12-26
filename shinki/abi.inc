int describe(ShinkiEmuDescriptor *d, E *) {
  static B formats[] = {bytes("mahoyo-steam")};
  static B languages[] = {bytes("zh-Hans"), bytes("zh-Hant"), bytes("ja"),
                          bytes("en")};
  static const ShinkiEmuConfigField config = [] {
    ShinkiEmuConfigField field{};
    field.id = bytes("language");
    field.label = bytes("Language");
    field.group = bytes("Game");
    field.default_value.kind = ShinkiEmuVALUE_ENUM;
    field.default_value.text = languages[0];
    static B labels[] = {bytes("简体中文"), bytes("繁體中文"), bytes("日本語"),
                         bytes("English")};
    field.choice_labels = labels;
    field.choices = languages;
    field.choice_count = 4;
    return field;
  }();
  static const ShinkiEmuConfigField fields[] = {
      config, [] {
        ShinkiEmuConfigField f{};
        f.id = bytes("font_path");
        f.label = bytes("Missing glyph font");
        f.group = bytes("Game");
        f.default_value.kind = ShinkiEmuVALUE_STRING;
        f.default_value.text = bytes("");
        f.max_bytes = 4096;
        f.flags = ShinkiEmuCONFIG_FLAG_FILE_PATH;
        return f;
      }()};
  *d = {{sizeof(*d), 4},
        bytes("hunex-gge"),
        bytes("mahoyo-steam-android-port"),
        bytes("0.6.16-shinki-2"),
        shinki_cpu_behavior,
        formats,
        1,
        fields,
        2,
        bytes("Mahoyo"),
        bytes("HUNEX General Game Engine"),
        {}};
  return 0;
}
int probe(B path, ShinkiEmuProbeResult *out, E *e) {
  return guard(e, [&] {
    auto p = fs::u8path(str(path));
    if (!fs::is_regular_file(p / "WoH.exe") ||
        !fs::is_regular_file(p / "data01100.hfa"))
      return 8;
    Bank bank(p);
    *out = {bytes("mahoyo-steam-2052410"), bytes("mahoyo-steam"), 10000, 0};
    return 0;
  });
}
int openGame(const ShinkiEmuOpenRequest *r, ShinkiEmuOpenResult *out, E *e) {
  return guard(e, [&] {
    if (!r || r->header.version != 4 || r->header.size < sizeof(*r) ||
        r->service_count > 256 || (r->service_count && !r->services))
      return 2;
    fs::path data;

    const void *table = nullptr;
    int dirs = shinki_find_service(r, bytes("shinki.emu.directories"), 1,
                                   sizeof(ShinkiEmuHostDirectoriesV1),
                                   alignof(ShinkiEmuHostDirectoriesV1), &table);
    if (dirs == ShinkiEmuOK)
      data =
          fs::u8path(str(static_cast<const ShinkiEmuHostDirectoriesV1 *>(table)
                             ->data_directory));
    else if (dirs != ShinkiEmuUNSUPPORTED)
      return dirs;
    ShinkiEmuAudioOutputV1 output{};
    if (auto status = shinki_audio_output_v1(r, &output))
      return status;
    // Desktop v4 may omit the directory service. The headless runner
    // redirects these environment variables to its isolated scratch root.
    if (data.empty()) {
#ifdef _WIN32
      if (auto base = _wgetenv(L"LOCALAPPDATA"); base && *base)
        data = fs::path(base) / "ShinkiEMU" / "cores-data";
#else
      if (auto base = std::getenv("XDG_DATA_HOME"); base && *base)
        data = fs::path(base) / "shinkiemu" / "cores-data";
      else if (auto home = std::getenv("HOME"); home && *home)
        data = fs::path(home) / ".local" / "share" / "shinkiemu" / "cores-data";
#endif
    }
    if (!data.is_absolute())
      throw std::runtime_error("Invalid host data directory");
    std::string lang = "zh-Hans";
    for (size_t i = 0; i < r->configuration_count; i++)
      if (str(r->configuration[i].id) == "language")
        lang = str(r->configuration[i].value.text);
    auto s = std::make_unique<Session>(fs::u8path(str(r->game_path)), data,
                                       r->session_epoch, lang);
    for (size_t i = 0; i < r->configuration_count; i++) {
      const auto &entry = r->configuration[i];
      if (str(entry.id) == "font_path" && entry.value.text.len)
        s->fallback.user = fontData(fs::u8path(str(entry.value.text)));
    }
    s->audio = output;
    s->accept(woh_snapshot(s->handle));
    s->begin = Clock::now();
    *out = {s.release(), 1, 1, surface};
    return 0;
  });
}
int input(S ptr, const ShinkiEmuInputEvent *events, size_t n, E *e) {
  return guard(e, [&] {
    auto &s = *(Session *)ptr;
    if (s.paused)
      return 0;
    for (size_t i = 0; i < n; i++) {
      auto &ev = events[i];
      if (s.regionEvent(ev))
        continue;
      if (!ev.pressed || ev.repeat)
        continue;
      if (ev.kind == 3 && ev.button == 1)
        s.point(ev.x, ev.y);
      else if (ev.kind == 3 && ev.button == 2)
        s.toggleHistory();
      else if (ev.kind == 1) {
        auto key = str(ev.physical_key);
        if (s.scene["modal"].is_object()) {
          if (key == "Enter" || key == "Space")
            s.tea("next");
          else if (key == "F5")
            s.tea("save");
          else if (key == "Escape")
            s.tea("title");
          continue;
        }
        if (s.settings) {
          if (key == "Escape")
            s.settings = false;
          continue;
        }
        if (key == "KeyB") {
          s.toggleHistory();
          continue;
        }
        if (s.scene["scene"] == "history") {
          if (key == "PageUp")
            s.historyOffset =
                std::min(std::max(0, int(s.scene["history"].size()) - 1),
                         s.historyOffset + 8);
          else if (key == "PageDown")
            s.historyOffset = std::max(0, s.historyOffset - 8);
          else if (key == "Escape" || key == "Enter" || key == "Space")
            s.toggleHistory();
          continue;
        }
        if (key.size() == 6 && key.substr(0, 5) == "Digit" && key[5] >= '1' &&
            key[5] <= '9') {
          int number = key[5] - '0';
          if (s.scene["choice"].is_object())
            s.select(number - 1);
          else
            s.slot = number;
          continue;
        }
        if (key == "Enter" || key == "Space") {
          if (s.scene["scene"] == "title")
            s.cmd("action", "start");
          else
            s.cmd("advance");
        } else if (key == "KeyA")
          s.cmd("auto");
        else if (key == "KeyS")
          s.cmd("skip");
        else if (key == "F5")
          s.cmd("save", std::to_string(s.slot));
        else if (key == "F9")
          s.cmd("load", std::to_string(s.slot));
        else if (key == "KeyH")
          s.cmd("hide");
        else if (key == "Escape")
          s.cmd("title");
      }
    }
    return 0;
  });
}
int control(S p, uint32_t c, E *e) {
  return guard(e, [&] {
    auto &s = *(Session *)p;
    if (c != 1 && c != 2)
      return 1;
    s.cmd(c == 1 ? "pause" : "resume");
    s.paused = c == 1;
    if (s.paused && s.audio.flush)
      s.audio.flush(s.audio.context);
    return 0;
  });
}
int state(S p, ShinkiEmuSessionState *out, E *) {
  auto &s = *(Session *)p;
  *out = {s.cancelled || s.scene["waiting"] == "exit" ? 5u
          : s.paused                                  ? 2u
                                                      : 1u,
          0,
          1,
          1,
          {}};
  return 0;
}
int frame(S p, ShinkiEmuFrameIdentity, ShinkiEmuFrameSurface *out, E *e) {
  return guard(e, [&] {
    auto &s = *(Session *)p;
    if (s.cancelled)
      return ShinkiEmuCANCELLED;
    s.tick();

    auto active = s.context.bind();
    s.draw();
    gles::gl_checked("Mahoyo scene");
    int status = s.capture.read(W, H, {s.epoch, 1, ++s.generation},
                                s.last * 1000000, *out);
    if (!status) {
      try {
        s.rendered();
      } catch (...) {
        out->cpu.release(out->cpu.owner);
        *out = {};
        throw;
      }
    }
    return status;
  });
}
int resolve(B name, uint32_t, const void **out) {
  static const ShinkiEmuProbeV1 probeApi{{sizeof(ShinkiEmuProbeV1), 1}, probe};
  static const ShinkiEmuCpuFrameV1 cpu{{sizeof(ShinkiEmuCpuFrameV1), 1}, frame};
  static const ShinkiEmuSessionControlV1 commands{
      {sizeof(ShinkiEmuSessionControlV1), 1}, control};
  static const ShinkiEmuHeader sound{sizeof(ShinkiEmuHeader), 1};
  auto is = [&](const char *id) {
    return name.data && name.len == strlen(id) &&
           !memcmp(name.data, id, name.len);
  };
  static B extensions[] = {bytes("ttf"), bytes("otf"), bytes("ttc")};
  static const ShinkiEmuConfigPathFieldV1 font{
      bytes("font_path"), bytes("Fonts"), extensions, 3, nullptr};
  static const ShinkiEmuConfigPathsV1 paths{{sizeof(paths), 1}, &font, 1};
  if (is("shinki.emu.config_paths"))
    *out = &paths;
  else if (is("shinki.emu.probe"))
    *out = &probeApi;
  else if (is("shinki.emu.cpu_frame"))
    *out = &cpu;
  else if (is("shinki.emu.session_control"))
    *out = &commands;
  else if (is("shinki.emu.audio_output"))
    *out = &sound;

#ifdef __ANDROID__
  else if (is("shinki.emu.android_context"))
    *out = android::Application::extension();
#endif
  return *out ? ShinkiEmuOK : ShinkiEmuUNSUPPORTED;
}
}
extern "C" EXPORT int shinki_emu_query(uint32_t v,
                                       const ShinkiEmuCoreApi **api) {
  using namespace shinki;
  static ShinkiEmuCoreApi impl{{sizeof(ShinkiEmuCoreApi), 4},
                               ShinkiEmuCORE_LAYOUT,
                               describe,
                               openGame,
                               input,
                               state,
                               [](S p) {
                                 auto &s = *(Session *)p;
                                 s.cancelled = true;
                                 if (s.audio.cancel)
                                   s.audio.cancel(s.audio.context);
                               },
                               [](S p, E *) {
                                 delete (Session *)p;
                                 return 0;
                               },

                               shinki_extensions_v1<resolve>};
  if (!api)
    return ShinkiEmuINVALID_ARGUMENT;
  *api = v == ShinkiEmuABI_VERSION ? &impl : nullptr;
  return *api ? ShinkiEmuOK : ShinkiEmuUNSUPPORTED;
}
