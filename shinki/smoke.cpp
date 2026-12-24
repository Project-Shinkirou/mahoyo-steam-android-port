#include "clocked_null.hpp"
extern "C" int shinki_emu_query(uint32_t, const ShinkiEmuCoreApi **);
int main(int argc, char **argv) try {
  if (argc != 5 || std::string(argv[3]) != "--audio-device" ||
      std::string(argv[4]) != "nullaudiodevice")
    return 2;
  const ShinkiEmuCoreApi *api = nullptr;
  ShinkiEmuError e{};
  auto ok = [&](int r) {
    if (r)
      throw std::runtime_error(std::to_string(r) + ": " +
                               std::string((char *)e.message, e.message_len));
  };
  ok(shinki_emu_query(4, &api));
  ShinkiEmuDescriptor d{};
  ok(api->describe(&d, &e));
  std::string game = argv[1],
              root = std::filesystem::absolute(argv[2]).string(), key = "Enter";
  auto bytes = [](const std::string &s) {
    return ShinkiEmuBytes{(const uint8_t *)s.data(), s.size()};
  };
  ShinkiEmuProbeResult probe{};
  auto extension = [&](const std::string &name) {
    const void *ptr = nullptr;
    ok(api->extension(bytes(name), 1, &ptr));
    return ptr;
  };
  auto probeApi =
      static_cast<const ShinkiEmuProbeV1 *>(extension("shinki.emu.probe"));
  auto cpu = static_cast<const ShinkiEmuCpuFrameV1 *>(
      extension("shinki.emu.cpu_frame"));
  auto commands = static_cast<const ShinkiEmuSessionControlV1 *>(
      extension("shinki.emu.session_control"));
  ok(probeApi->probe(bytes(game), &probe, &e));
  ShinkiEmuOpenRequest req{};
  req.header = {sizeof(req), 4};
  req.game_path = bytes(game);
  req.session_epoch = 42;
  ShinkiEmuHostDirectoriesV1 dirs{{}, bytes(root)};
  ClockedNull sink;
  ShinkiEmuAudioOutputV1 audio{{sizeof(audio), 1},    &sink,
                               ClockedNull::output,   ClockedNull::flush,
                               ClockedNull::progress, ClockedNull::cancel};
  std::string dirName = "shinki.emu.directories",
              audioName = "shinki.emu.audio_output";
  ShinkiEmuServiceEntry services[] = {
      {bytes(dirName), 1, sizeof(dirs), &dirs},
      {bytes(audioName), 1, sizeof(audio), &audio}};
  req.services = services;
  req.service_count = 2;
  ShinkiEmuOpenResult opened{};
  ok(api->open(&req, &opened, &e));
  auto s = opened.session;
  ShinkiEmuFrameIdentity last{};
  for (int i = 0; i < 145; i++) {
    if (i == 1 || i == 39 || i == 57 || i == 78 || i == 100 || i == 124) {
      ShinkiEmuInputEvent ev{};
      ev.kind = 1;
      ev.pressed = 1;
      ev.physical_key = bytes(key);
      ev.displayed = last;
      ok(api->input(s, &ev, 1, &e));
    }
    if (i == 43 || i == 65) {
      std::string code = i == 43 ? "F5" : "F9";
      ShinkiEmuInputEvent ev{};
      ev.kind = 1;
      ev.pressed = 1;
      ev.physical_key = bytes(code);
      ev.displayed = last;
      ok(api->input(s, &ev, 1, &e));
    }
    if (i == 35) {
      ok(commands->control(s, 1, &e));
      ok(commands->control(s, 2, &e));
    }
    ShinkiEmuFrameSurface f{};
    ok(cpu->frame(s, last, &f, &e));
    last = f.identity;
    if (i == 0 || i == 38 || i == 76 || i == 144) {
      std::ofstream out(root + "/" + std::to_string(i) + ".rgba",
                        std::ios::binary);
      out.write((const char *)f.cpu.pixels.data, f.cpu.pixels.len);
      if (!out)
        throw std::runtime_error("capture failed");
    }
    f.cpu.release(f.cpu.owner);
    std::this_thread::sleep_for(std::chrono::milliseconds(12));
  }
  ok(api->close(s, &e));
  std::cout << "frames=" << last.generation << " samples=" << sink.played
            << " peak=" << sink.peak << "\n";
  return sink.peak > 0 && sink.played == sink.accepted ? 0 : 1;
} catch (std::exception &x) {
  std::cerr << x.what() << "\n";
  return 1;
}
