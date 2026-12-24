#include "clocked_null.hpp"
#include "core.cpp"
int main(int argc, char **argv) try {
  if (argc != 5 || std::string(argv[3]) != "--audio-device" ||
      std::string(argv[4]) != "nullaudiodevice")
    return 2;
  for (const std::string lang : {"zh-Hans", "zh-Hant", "en", "ja"}) {
    ClockedNull audio;
    shinki::J point;
    for (int attempt = 0; attempt < 2; ++attempt) {
      shinki::Session s(std::filesystem::u8path(argv[1]),
                        std::filesystem::absolute(argv[2]), 55 + attempt, lang);
      s.audio = {{sizeof(s.audio), 1},  &audio,
                 ClockedNull::output,   ClockedNull::flush,
                 ClockedNull::progress, ClockedNull::cancel};
      s.accept(woh_snapshot(s.handle));
      if (!attempt) {
        s.cmd("action", "start");
        for (int i = 0; i < 100; ++i) {
          s.begin -= std::chrono::milliseconds(200);
          s.tick();
          if (s.scene["waiting"] == "input" &&
              !s.scene["revealing"].get<bool>() &&
              s.scene["canSave"].get<bool>())
            break;
        }
      } else
        s.cmd("load", "1");
      if (s.scene["text"].empty() || s.scene["language"] != lang)
        throw std::runtime_error("No restored dialogue");
      auto state =
          shinki::J::array({s.scene["module"], s.scene["modulePc"],
                            s.scene["textLine"], s.scene["text"][0]["text"]});
      if (!attempt) {
        point = state;
        s.cmd("save", "1");
      } else {
        if (point != state)
          throw std::runtime_error("Saved position changed");
        auto binding = s.context.bind();
        s.draw();
        shinki::gles::gl_checked("draw");
        ShinkiEmuFrameSurface f{};
        if (s.capture.read(1920, 1080, {s.epoch, 1, 1}, 0, f))
          throw std::runtime_error("Capture");
        std::ofstream out(std::filesystem::path(argv[2]) / (lang + ".rgba"),
                          std::ios::binary);
        out.write((const char *)f.cpu.pixels.data, f.cpu.pixels.len);
        f.cpu.release(f.cpu.owner);
        if (!out || audio.played != audio.accepted)
          throw std::runtime_error("Output failure");
        std::cout << lang << " restored " << state[0] << " pc=" << state[1]
                  << " pcm=" << audio.played << std::endl;
      }
    }
  }
  return 0;
} catch (std::exception &e) {
  std::cerr << e.what() << std::endl;
  return 1;
}
