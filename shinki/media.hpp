#pragma once
#include "android_movie.hpp"
#include "win_seek.hpp"
#if !defined(_WIN32) && !defined(__ANDROID__)
#define SHINKI_AV
#include "linux_movie.hpp"
#endif
extern "C" {
void *mahoyo_sound(const uint8_t *, size_t, bool, uint32_t, uint32_t);
bool mahoyo_mix(void *, float *, size_t, float, float);
void mahoyo_drop_sound(void *);
#ifdef _WIN32
void *mahoyo_video(const char *, uint64_t, uint64_t, uint64_t *);
void mahoyo_drop_video(void *);
const wchar_t *mahoyo_video_path(const void *);
int mahoyo_video_next(void *, ShinkiBgraView *);
#endif
}
namespace shinki {
inline EGLDisplay display() {
  auto d = eglGetDisplay(EGL_DEFAULT_DISPLAY);
  gles::checked(eglInitialize(d, nullptr, nullptr), "Mahoyo EGL");
  return d;
}
struct Track {
  uint64_t id = 0;
  float volume = 1, pan = 64;
  bool loop = false;
  std::unique_ptr<void, decltype(&mahoyo_drop_sound)> decoder{
      nullptr, mahoyo_drop_sound};
  void open(const Bank &bank, const J &action) {
    decoder.reset();
    id = action.at("id");
    auto key = action.at("name").get<std::string>();
    if (key.empty())
      return;
    auto data = bank.get(key);
    if (data.size() < 68 || memcmp(data.data() + 64, "OggS", 4))
      throw std::runtime_error("Invalid HW/Ogg stream");
    auto word = [&](int i) {
      uint32_t v;
      memcpy(&v, data.data() + i, 4);
      return v;
    };
    loop = action.value("loop", false);
    decoder.reset(mahoyo_sound(data.data() + 64, data.size() - 64, loop,
                               word(28), word(32)));
    if (!decoder)
      throw std::runtime_error("CoreKit audio: " + key);
  }
  void mix(float *data, size_t frames) {
    if (decoder && !mahoyo_mix(decoder.get(), data, frames, volume, pan))
      decoder.reset();
  }
};
#ifdef _WIN32
struct Movie {
  uint64_t duration = 0, position = 0, serial = 0, clock = 0;
  bool eof = false;
  ShinkiBgraView image{};
  std::unique_ptr<void, decltype(&mahoyo_drop_video)> worker{nullptr,
                                                             mahoyo_drop_video};
  // Only used for non-linear jumps. Destroy before the worker releases its
  // staged file.
  std::unique_ptr<SeekReader> tail;
  explicit Movie(const Bank::Ref &ref) {
    worker.reset(mahoyo_video(ref.file.u8string().c_str(), ref.offset, ref.size,
                              &duration));
    if (!worker || duration == 0 || duration > 86400000)
      throw std::runtime_error(
          "Cannot open Steam MP4 with CoreKit video worker");
  }
  void seek(uint64_t target, uint64_t token) {
    image = {};
    if (!tail) {
      auto file = mahoyo_video_path(worker.get());
      if (!file)
        throw std::runtime_error("No staged movie");
      tail = std::make_unique<SeekReader>(file);
    }
    tail->seek(target, token);
    clock = position = target;
    serial = token;
    eof = false;
  }
  void step(uint64_t delta) {
    if (tail) {
      tail->step(delta);
      position = tail->position;
      eof = tail->eof;
      return;
    }
    clock = std::min(duration, clock + delta);
    while (!eof && (!image.data || position < clock || clock == duration)) {
      image = {};
      auto status = mahoyo_video_next(worker.get(), &image);
      if (status < 0)
        throw std::runtime_error("Movie frame failed");
      if (!status) {
        eof = true;
        break;
      }
      position = image.pts_us / 1000;
    }
  }
  bool present(Draw &gpu) {
    if (tail) {
      if (tail->pixels.empty())
        return false;
      gpu.movie.upload(gles::RgbaFrame{tail->pixels.data(), tail->pixels.size(),
                                       W * 4, W, H, position * 1000, serial},
                       serial);
      gpu.presentMovie();
      return true;
    }
    if (!image.data)
      return false;
    gpu.movie.upload(image, image.generation);
    gpu.presentMovie();
    return true;
  }
};
#else
struct Movie : NativeMovie {
  using NativeMovie::NativeMovie;
  bool present(Draw &gpu) {
    if (pixels.empty())
      return false;
    gpu.movie.upload(gles::RgbaFrame{pixels.data(), pixels.size(), W * 4, W, H,
                                     position * 1000, serial},
                     serial);
    gpu.presentMovie();
    return true;
  }
};
#endif
} // namespace shinki
