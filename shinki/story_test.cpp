// The game clock advances in controlled steps. PCM is still mixed into a
// clocked null sink. Sample presentation only at the checkpoints below.
#include "clocked_null.hpp"
#include "core.cpp"
int main(int argc, char **argv) try {
  if (argc != 5 || std::string(argv[3]) != "--audio-device" ||
      std::string(argv[4]) != "nullaudiodevice")
    return 2;
  namespace fs = std::filesystem;
  ClockedNull sink;
  shinki::Session s(fs::u8path(argv[1]), fs::absolute(argv[2]), 31, "zh-Hans");
  s.audio = {{sizeof(s.audio), 1},  &sink,
             ClockedNull::output,   ClockedNull::flush,
             ClockedNull::progress, ClockedNull::cancel};
  s.accept(woh_snapshot(s.handle));
  s.cmd("action", "start");
  int movieFrames = 0, waits = 0;
  auto snap = [&](std::string label) {
    auto current = s.context.bind();
    s.draw();
    shinki::gles::gl_checked("test draw");
    ShinkiEmuFrameSurface f{};
    if (s.capture.read(1920, 1080, {31, 1, ++s.generation}, s.last * 1000000,
                       f))
      throw std::runtime_error("capture");
    std::ofstream out(fs::path(argv[2]) / (label + ".rgba"), std::ios::binary);
    out.write((const char *)f.cpu.pixels.data, f.cpu.pixels.len);
    size_t lit = 0;
    if (label == "opening")
      for (size_t k = 0; k < f.cpu.pixels.len; k += 4)
        lit += f.cpu.pixels.data[k] + f.cpu.pixels.data[k + 1] +
                   f.cpu.pixels.data[k + 2] >
               16;
    f.cpu.release(f.cpu.owner);
    if (label == "opening") {
      std::cout << "movie lit pixels=" << lit << std::endl;
      if (lit < 10000)
        throw std::runtime_error("Black movie frame");
    }
    if (!out)
      throw std::runtime_error("capture write failed");
    s.rendered();
  };
  for (int tick = 0; tick < 6000; tick++) {
    s.begin -= std::chrono::milliseconds(400);
    s.tick();
    if (s.scene["movie"].is_object()) {
      if (++movieFrames == 24) {
        snap("opening");
        s.cmd("advance");
        std::cout << "skip requested" << std::endl;
      }
    } else if (s.scene["waiting"] == "input" || s.scene["waiting"] == "voice") {
      if (movieFrames) {
        snap("after");
        std::cout << s.scene["module"] << " " << s.scene["modulePc"]
                  << " waits=" << waits << " movieTicks=" << movieFrames
                  << " pcm=" << sink.played << " peak=" << sink.peak
                  << std::endl;
        return movieFrames > 24 && sink.peak > 0 ? 0 : 1;
      }
      if (++waits == 3) {
        s.toggleHistory();
        snap("history");
        s.toggleHistory();
      }
      if (waits % 40 == 0) {
        snap("stage" + std::to_string(waits));
        std::cout << "wait=" << waits << std::endl;
      }
      s.cmd("advance");
    }
  }
  std::cerr << "stalled " << s.scene["module"] << " " << s.scene["waiting"]
            << std::endl;
  return 1;
} catch (std::exception &e) {
  std::cerr << e.what() << std::endl;
  return 1;
}
