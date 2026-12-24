
#include "glyphs.hpp"
#include "json.hpp"
#include "tables.hpp"
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <map>
#include <optional>
#include <shinki_android.hpp>
#include <shinki_gles.hpp>
#include <shinki_services.h>
#ifdef _WIN32
#define EXPORT __declspec(dllexport)
#else
#define EXPORT __attribute__((visibility("default")))
#endif
namespace shinki {
using J = nlohmann::json;
using Clock = std::chrono::steady_clock;
using B = ShinkiEmuBytes;
using E = ShinkiEmuError;
using S = ShinkiEmuSession;
constexpr int W = 1920, H = 1080;
constexpr ShinkiEmuSurfaceInfo surface{
    1, 1, 1, ShinkiEmuALPHA_IGNORED, 1, {W, H}, {W, H}, W * 4};
B bytes(const char *s) { return {(const uint8_t *)s, strlen(s)}; }
std::string str(B b) {
  if (!b.len)
    return {};
  if (!b.data || b.len > 65536)
    throw std::runtime_error("Invalid span");
  return {(const char *)b.data, b.len};
}
template <class F> int guard(E *e, F f) noexcept {
  try {
    return f();
  } catch (const std::exception &x) {
    if (e) {
      *e = {};
      e->message_len = std::min(strlen(x.what()), sizeof(e->message));
      memcpy(e->message, x.what(), e->message_len);
    }
    return 6;
  } catch (...) {
    return 7;
  }
}

}
#include "draw.hpp"
#include "fallback.hpp"
#include "media.hpp"
namespace shinki {
struct Session {
  Bank bank;
  fs::path work;
  gles::Context context;
  std::unique_ptr<Draw> renderer;
  gles::Capture<3> capture;
  std::unique_ptr<Movie> movie;
  uint64_t movieTime = 0;
  Glyphs glyphs;
  Fallback fallback;
  std::string suffix;
  uint64_t handle = 0, epoch, generation = 0;
  std::atomic<bool> cancelled{false};
  bool paused = false;
  int historyOffset = 0, slot = 1;
  bool settings = false;
  // Acknowledge only the scene which actually reached the CPU surface.

  void rendered() {
    auto r = scene["inputRegion"];
    if (!r.is_object() || paused)
      return;
    bool released = r.value("jumpRelease", "0") != "0";
    if (!released && !r.value("readyPending", false))
      return;
    std::string arg =
        r.at("generation").get<std::string>() + " " +
        r.at(released ? "jumpRelease" : "request").get<std::string>() + " " +
        scene["version"].dump() + " 1920 1080";
    cmd(released ? "inputJumpReleased" : "inputUiReady", arg);
  }

#include "input.inc"
  J scene;
  Clock::time_point begin = Clock::now();
  uint64_t last = 0;
  std::map<std::string, Track> tracks;
  ShinkiEmuAudioOutputV1 audio{};
  Session(fs::path game, fs::path save, uint64_t ep, const std::string &lang)

      : bank(game), context(display(), W, H),
        suffix(lang == "zh-Hans"   ? "zc"
               : lang == "zh-Hant" ? "zt"
                                   : lang),
        epoch(ep) {
    auto dst = save / "mahoyo" / "steam11" / "game";
    work = dst;
    glyphs.load(bank, suffix);
    bank.prepare(dst);
    tables(game, dst, bank);
    handle =
        woh_create_configured(dst.u8string().c_str(), "vanilla", lang.c_str());
  }
  ~Session() {

    if (renderer) {
      try {
        auto current = context.bind();
        renderer.reset();
      } catch (...) {
        renderer.release();
      }
    }
    if (handle)
      woh_destroy(handle);
  }
  void accept(const char *raw) {
    scene = J::parse(raw);
    auto error = scene.value("error", "");
    if (!error.empty())
      throw std::runtime_error(error);
  }
  void cmd(const std::string &k, std::string arg = "") {
    accept(woh_command(handle, k.c_str(), arg.c_str()));
  }

  void playback() {
    if (!scene["movie"].is_object()) {
      movie.reset();
      return;
    }
    auto meta = scene["movie"];
    auto id = meta["id"].dump();
    auto now = uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(
                            Clock::now() - begin)
                            .count());
    if (!movie) {
      auto key = "opening_" + suffix + ".mp4";
      auto &ref = bank.index.at(key);
#ifdef _WIN32
      movie = std::make_unique<Movie>(ref);
#else
      auto path = work / key;
      if (fs::is_symlink(path))
        throw std::runtime_error("Invalid movie cache");
      if (!fs::exists(path) || fs::file_size(path) != ref.size) {
        std::ifstream input(ref.file, std::ios::binary);
        std::ofstream output(path, std::ios::binary);
        for (uint64_t i = 0; i < ref.size;) {
          auto block = read(input, ref.offset + i,
                            std::min<uint64_t>(1024 * 1024, ref.size - i));
          if (!output.write((char *)block.data(), block.size()))
            throw std::runtime_error("Movie cache write");
          i += block.size();
        }
      }

      movie = std::make_unique<Movie>(path);
#endif
      cmd("moviePrepared", id + " " + std::to_string(movie->duration));
      movieTime = 0;
      return;
    }
    auto serial = meta.value("seekSerial", uint64_t(0));
    if (serial != movie->serial) {
      auto target = meta.at("seekToMs").get<uint64_t>();
      movie->seek(target, serial);
      cmd("movieSeeked", id + " " + std::to_string(target) + " " +
                             std::to_string(movie->duration) + " " +
                             std::to_string(serial));
      movieTime = 0;
    }
    movie->step(movieTime ? std::min<uint64_t>(100, now - movieTime) : 0);
    movieTime = now;
    auto pos = movie->eof ? movie->duration : movie->position;
    cmd(movie->eof ? "movieEnded" : "moviePosition",
        id + " " + std::to_string(pos) + " " + std::to_string(movie->duration) +
            " " + std::to_string(serial));
    if (movie->eof)
      movie.reset();
  }

  void tick() {
    if (paused)
      return;
    auto now = uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(
                            Clock::now() - begin)
                            .count());
    if (scene["waiting"] == "transitionReady") {
      auto &ack = scene["alphaRulePrepareAck"];
      cmd("transitionReady", ack.is_string()
                                 ? ack.get<std::string>()
                                 : scene["transition"]["id"].dump());
    }
    woh_wave_clock(handle, now);
    cmd("tick", std::to_string(now));
#if defined(_WIN32) || defined(SHINKI_AV) || defined(__ANDROID__)
    playback();
#else
    if (scene["movie"].is_object())
      throw std::runtime_error("Opening video backend unavailable");
#endif
    if (audio.write) {
      for (auto &a : scene["audio"]) {
        auto &track = tracks[a.at("channel").get<std::string>()];
        if (track.id != a["id"])
          track.open(bank, a);
        track.volume = a.value("volume", 1.f);
        track.pan = a.value("pan", 64.f);
      }
      size_t frames = std::min<uint64_t>(now - last, 100) * 48;
      if (frames) {
        std::vector<float> pcm(frames * 2);
        for (auto &[key, t] : tracks) {
          auto playing = bool(t.decoder);
          t.mix(pcm.data(), frames);
          if (playing && !t.decoder && !t.loop)
            cmd("audioEnded", key + " " + std::to_string(t.id));
        }
        for (auto &s : pcm)
          s = std::clamp(s, -1.f, 1.f);
        auto status = audio.write(audio.context, pcm.data(), frames);
        if (status != 0 && !cancelled)
          throw std::runtime_error("Audio service rejected PCM");
      }
    }
    last = now;
  }

  void draw() {
    if (!renderer)
      renderer = std::make_unique<Draw>();
    auto &gpu = *renderer;
    gpu.begin(scene);
    if (movie && movie->present(gpu))
      return;
    auto shade = [&]() {
      auto &tex = gpu.texture(bank, "#solid");
      gpu.sprite(tex.data.id(), 1, 1, 0, 0, W, H, .75f, {}, nullptr, 0);
    };
    J layers = scene["layers"];
    if (scene["choice"].is_object()) {
      for (auto &option : scene["choice"]["items"])
        if (option.contains("image"))
          layers.push_back({{"image", option["image"]},
                            {"x", option["x"]},
                            {"y", option["y"]},
                            {"w", option["width"]},
                            {"h", option["height"]}});
    }

    for (auto &layer : layers) {
      float alpha = layer.value("alpha", 1.f);
      if (alpha <= 0)
        continue;
      auto key = lower(layer.value("image", ""));
      int tint = 0xffffff;
      if (key.empty()) {
        auto color = layer.value("color", "");
        if (color.size() != 7 || color[0] != '#')
          continue;
        tint = std::stoi(color.substr(1), nullptr, 16);
        key = "#solid";
      }
      if (auto i = key.find("_ja."); i != std::string::npos) {
        auto local = key;
        local.replace(i, 4, "_" + suffix + ".");
        if (bank.index.count(local))
          key = local;
      }
      auto &tex = gpu.texture(bank, key);
      std::array<float, 4> crop{};
      if (layer.contains("source"))
        crop = layer.at("source").get<std::array<float, 4>>();
      gpu.sprite(tex.data.id(), tex.w, tex.h,
                 layer.value("x", 0.f) + layer.value("pixelOffsetX", 0.f),
                 layer.value("y", 0.f) + layer.value("pixelOffsetY", 0.f),
                 layer.value("w", float(tex.w)), layer.value("h", float(tex.h)),
                 alpha, crop, &layer, tint);
    }
    gpu.finish(scene, bank);
    J lines = scene["text"];
#include "menu.inc"
    for (auto &t : lines) {
      int size = t.value("fontSize", 48), left = t.value("x", 0), x = left,
          y = t.value("y", 0) + size;
      int remaining = t.value("visibleCharacters", 100000);
      double alpha = t.value("alpha", 1.);
      auto msg = t.value("text", "");
      for (size_t i = 0; i < msg.size() && remaining-- > 0;) {
        size_t first = i;
        unsigned cp = (unsigned char)msg[i++];
        if (cp >= 128) {
          int n = cp < 224 ? 1 : cp < 240 ? 2 : 3;
          cp &= 127 >> (n + 1);
          while (n-- && i < msg.size())
            cp = cp * 64 + (msg[i++] & 63);
        }
        if (cp == '\n' || x >= left + t.value("w", 1320)) {
          x = left;
          y += size * 1.38;
          if (cp == '\n')
            continue;
        }
        uint32_t packed = 0;
        for (auto k = first; k < i; k++)
          packed = packed * 256 + (unsigned char)msg[k];
        if (auto glyph = glyphs.cells.find(packed);
            glyph != glyphs.cells.end()) {

          auto &g = glyph->second;
          auto &atlas = gpu.texture(bank, g.page);
          auto advance = std::max(1, int(g.w * size / 73));
          gpu.sprite(atlas.data.id(), atlas.w, atlas.h, x, y - size, advance,
                     size, alpha,
                     {float(g.x), float(g.y), float(g.w), float(g.h)});
          x += advance;
        } else {
          fallback.draw(gpu, cp, suffix, x, y, size, alpha);
          x += size;
        }
      }
    }
  }
};
#include "abi.inc"
