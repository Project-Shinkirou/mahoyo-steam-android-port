#pragma once
#include "shaders.inc"
#include <shinki_gles.hpp>

// Translate the upstream scene snapshot into draws with SceneRenderer's GLSL.
// All GL objects belong to the session's offscreen context.
namespace shinki {
struct Draw {
  // Upstream samples an Android SurfaceTexture. Here CoreKit supplies a
  // conventional 2D texture; retain the original RGB-only movie output.
  static std::string movieSource() {
    std::string s = MOVIE_FRAGMENT;
    auto extension = s.find("#extension GL_OES_EGL_image_external_essl3");
    if (extension != s.npos)
      s.erase(extension, s.find('\n', extension) - extension);
    const std::string name = "samplerExternalOES";
    s.replace(s.find(name), name.size(), "sampler2D");
    return s;
  }
  gles::Program moviePass{MOVIE_VERTEX, movieSource().c_str()};
  void presentMovie() {
    auto p = moviePass.id();
    glUseProgram(p);
    glDisable(GL_BLEND);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, movie.id());
    glUniform1i(glGetUniformLocation(p, "uMovie"), 0);
    const GLfloat identity[16] = {1, 0, 0, 0, 0, 1, 0, 0,
                                  0, 0, 1, 0, 0, 0, 0, 1};
    glUniformMatrix4fv(glGetUniformLocation(p, "uTransform"), 1, GL_FALSE,
                       identity);
    quad(p, 0, 0, W, H, 0, 0, 1, 1);
  }

  gles::Program program{VERTEX, FRAGMENT}, mask{VERTEX, MASK_FRAGMENT};
  struct Texture {
    gles::VideoTexture data;
    int w = 0, h = 0;
  };
  std::map<std::string, Texture> images;
  gles::VideoTexture movie;
  GLuint vbo = 0, previous = 0, destination = 0;
  size_t bytes = 0;
  int transition = -1;
  Draw() {
    glGenBuffers(1, &vbo);
    for (auto p : {&previous, &destination}) {
      glGenTextures(1, p);
      glBindTexture(GL_TEXTURE_2D, *p);
      glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, W, H);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    }
    glViewport(0, 0, W, H);
    glDisable(GL_DITHER);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    gles::gl_checked("offscreen viewport");
  }
  ~Draw() {
    glDeleteBuffers(1, &vbo);
    glDeleteTextures(1, &previous);
    glDeleteTextures(1, &destination);
  }
  Texture &texture(Bank &bank, std::string key) {
    if (auto found = images.find(key); found != images.end())
      return found->second;
    Image src;
    if (key == "#solid")
      src = {1, 1, {255, 255, 255, 255}};
    else if (auto i = bank.baseImage.find(key); i != bank.baseImage.end())
      src = decodeComposed(view(bank.get(i->second)), view(bank.get(key)));
    else
      src = decodeImage(view(bank.get(key)));
    if (key.rfind("font_", 0) == 0)
      for (size_t i = 3; i < src.rgba.size(); i += 4)
        src.rgba[i] = std::clamp((int(src.rgba[i]) - 42) * 255 / 213, 0, 255);
    if (bytes + src.rgba.size() > 320u * 1024 * 1024) {
      images.clear();
      bytes = 0;
    }
    auto &t = images[key];
    t.w = src.width;
    t.h = src.height;
    t.data.upload(gles::RgbaFrame{src.rgba.data(), src.rgba.size(),
                                  size_t(t.w) * 4, t.w, t.h, 0, 0},
                  0);
    bytes += src.rgba.size();
    return t;
  }
  void copy(GLuint tex) {
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, tex);
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, W, H);
    glActiveTexture(GL_TEXTURE0);
  }
  void quad(GLuint p, float x, float y, float w, float h, float u, float v,
            float du, float dv, float rot = 0, float px = .5, float py = .5) {
    float a = rot * 3.141592653589793 / 180., c = std::cos(a), s = std::sin(a),
          vertices[16];
    for (int k = 0; k < 4; k++) {
      float i = k % 2, j = k / 2, X = (i - px) * w, Y = (j - py) * h;
      vertices[4 * k] = (x + px * w + c * X - s * Y) * 2 / W - 1;
      vertices[4 * k + 1] = 1 - (y + py * h + s * X + c * Y) * 2 / H;
      vertices[4 * k + 2] = u + i * du;
      vertices[4 * k + 3] = v + j * dv;
    }
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof vertices, vertices, GL_STREAM_DRAW);
    for (int k = 0; k < 2; k++) {
      auto attr = glGetAttribLocation(p, k ? "aUv" : "aPosition");
      if (attr < 0)
        throw std::runtime_error("Missing GLSL vertex attribute");
      glEnableVertexAttribArray(attr);
      glVertexAttribPointer(attr, 2, GL_FLOAT, GL_FALSE, 16,
                            reinterpret_cast<void *>(uintptr_t(8 * k)));
    }
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
  }
  void sprite(GLuint tex, int tw, int th, float x, float y, float w, float h,
              float alpha, std::array<float, 4> crop = {},
              const J *layer = nullptr, int color = 0xffffff) {
    if (w <= 0 || h <= 0 || alpha <= 0)
      return;
    auto p = program.id();
    glUseProgram(p);
    auto uniform = [&](const char *name) {
      return glGetUniformLocation(p, name);
    };
    auto val = [&](const char *key) {
      return layer ? layer->value(key, 0) : 0;
    };
    auto mode = val("blend");
    if (mode && mode != 3) {
      copy(destination);
      glDisable(GL_BLEND);
    } else {
      glEnable(GL_BLEND);
      glBlendFunc(GL_ONE, mode == 3 ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
    }
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, tex);
    glUniform1i(uniform("uImage"), 0);
    glUniform1i(uniform("uDestination"), 1);
    glUniform2f(uniform("uViewport"), W, H);
    glUniform2f(uniform("uSize"), tw, th);
    glUniform1i(uniform("uBlend"), mode);
    glUniform1i(uniform("uBlendFlag"), val("blendFlag"));
    glUniform1i(uniform("uColorMode"), val("colorMode"));
    glUniform1i(uniform("uContrast"), val("colorValue"));
    glUniform1i(uniform("uBrightness"), val("brightness"));
    glUniform1i(uniform("uRgb"), val("rgb"));
    glUniform1f(uniform("uOpacity"), alpha);
    glUniform4f(uniform("uTint"), ((color >> 16) & 255) / 255.f,
                ((color >> 8) & 255) / 255.f, (color & 255) / 255.f, 1);
    if (!crop[2] || !crop[3])
      crop = {0, 0, float(tw), float(th)};
    auto [u, v, du, dv] = crop;
    glUniform4f(uniform("uBounds"), (std::min(u, u + du) + .5f) / tw,
                (std::min(v, v + dv) + .5f) / th,
                (std::max(u, u + du) - .5f) / tw,
                (std::max(v, v + dv) - .5f) / th);
    quad(p, x, y, w, h, u / tw, v / th, du / tw, dv / th,
         layer ? layer->value("rotation", 0.f) : 0,
         layer ? layer->value("pivotX", .5f) : .5f,
         layer ? layer->value("pivotY", .5f) : .5f);
  }
  void begin(const J &s) {
    if (s["transition"].is_object()) {
      int id = s["transition"].value("id", 0);
      if (id != transition) {
        copy(previous);
        transition = id;
      }
    } else
      transition = -1;
    glClear(GL_COLOR_BUFFER_BIT);
  }
  void finish(const J &s, Bank &bank) {
    if (transition < 0)
      return;
    auto &t = s.at("transition");
    auto name = lower(t.value("mask", ""));
    if (name.empty() || !bank.index.count(name)) {
      sprite(previous, W, H, 0, 0, W, H, t.value("oldOpacity", 0.f),
             {0, H, W, -H});
      return;
    }
    auto &rule = texture(bank, name);
    auto p = mask.id();
    glUseProgram(p);
    auto loc = [&](const char *k) { return glGetUniformLocation(p, k); };
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, rule.data.id());
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, previous);
    glUniform1i(loc("uOldFrame"), 0);
    glUniform1i(loc("uRule"), 1);
    glUniform4f(loc("uArea"), 0, 0, W, H);
    glUniform1f(loc("uHeight"), H);
    glUniform1i(loc("uProgress"), t.value("progress256", 0));
    glUniform1i(loc("uStrength"), t.value("strength", 256));
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    quad(p, 0, 0, W, H, 0, 1, 1, -1);
  }
};
} // namespace shinki
