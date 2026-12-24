#pragma once
#include <algorithm>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <vector>
#ifdef __ANDROID__
#include <fcntl.h>
#include <media/NdkImageReader.h>
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaExtractor.h>
#include <memory>
#include <unistd.h>
namespace shinki {
// The Steam opening is a 1080p AVC track. The game sequences the sound
// separately.
struct NativeMovie {
  AMediaExtractor *src = nullptr;
  AMediaCodec *codec = nullptr;
  AImageReader *sink = nullptr;
  std::vector<uint8_t> pixels;
  uint64_t duration = 0, serial = 0, position = 0, clock = 0;
  bool eof = false, draining = false, started = false;
  static void check(media_status_t code) {
    if (code != AMEDIA_OK)
      throw std::runtime_error("Android video status " + std::to_string(code));
  }
  explicit NativeMovie(const std::filesystem::path &file) {
    try {
      auto size = std::filesystem::file_size(file);
      src = AMediaExtractor_new();
      if (!src)
        throw std::bad_alloc();
      int fd = ::open(file.c_str(), O_RDONLY | O_CLOEXEC);
      if (fd < 0)
        throw std::runtime_error("Opening movie read failed");
      auto result = AMediaExtractor_setDataSourceFd(src, fd, 0, size);
      ::close(fd);
      check(result);
      std::unique_ptr<AMediaFormat, decltype(&AMediaFormat_delete)> format(
          AMediaExtractor_getTrackFormat(src, 0), AMediaFormat_delete);
      int64_t us = 0;
      if (!format ||
          !AMediaFormat_getInt64(format.get(), AMEDIAFORMAT_KEY_DURATION,
                                 &us) ||
          us <= 0)
        throw std::runtime_error("Opening has no duration");
      duration = us / 1000;
      check(AMediaExtractor_selectTrack(src, 0));
      check(AImageReader_new(1920, 1080, AIMAGE_FORMAT_YUV_420_888, 3, &sink));
      ANativeWindow *surface = nullptr;
      check(AImageReader_getWindow(sink, &surface));
      codec = AMediaCodec_createDecoderByType("video/avc");
      if (!codec)
        throw std::runtime_error("AVC decoder unavailable");
      check(AMediaCodec_configure(codec, format.get(), surface, nullptr, 0));
      check(AMediaCodec_start(codec));
      started = true;
    } catch (...) {
      release();
      throw;
    }
  }
  void release() {
    if (codec) {
      if (started)
        AMediaCodec_stop(codec);
      AMediaCodec_delete(codec);
    }
    if (sink)
      AImageReader_delete(sink);
    if (src)
      AMediaExtractor_delete(src);
  }
  ~NativeMovie() { release(); }
  void seek(uint64_t ms, uint64_t generation) {
    check(AMediaCodec_flush(codec));
    check(AMediaExtractor_seekTo(src, ms * 1000,
                                 AMEDIAEXTRACTOR_SEEK_PREVIOUS_SYNC));
    serial = generation;
    clock = ms;
    position = 0;
    eof = draining = false;
  }
  void step(uint64_t elapsed) {
    clock = std::min(duration, clock + elapsed);
    for (int n = 0; n < 12 && !eof &&
                    (position < clock || pixels.empty() || clock == duration);
         ++n) {
      if (!draining) {
        auto ix = AMediaCodec_dequeueInputBuffer(codec, 0);
        if (ix >= 0) {
          size_t capacity = 0;
          auto dst = AMediaCodec_getInputBuffer(codec, ix, &capacity);
          if (!dst)
            throw std::runtime_error("Missing AVC buffer");
          auto bytes = AMediaExtractor_readSampleData(src, dst, capacity);
          if (bytes < 0) {
            check(AMediaCodec_queueInputBuffer(
                codec, ix, 0, 0, 0, AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM));
            draining = true;
          } else {
            check(AMediaCodec_queueInputBuffer(
                codec, ix, 0, bytes, AMediaExtractor_getSampleTime(src), 0));
            AMediaExtractor_advance(src);
          }
        }
      }
      AMediaCodecBufferInfo info{};
      auto index = AMediaCodec_dequeueOutputBuffer(codec, &info, 1000);
      if (index < 0)
        continue;
      position = std::max<int64_t>(0, info.presentationTimeUs) / 1000;
      eof = (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) != 0;
      check(AMediaCodec_releaseOutputBuffer(codec, index,
                                            !eof && position >= clock));
    }
    AImage *image = nullptr;
    auto status = AImageReader_acquireLatestImage(sink, &image);
    if (status == AMEDIA_IMGREADER_NO_BUFFER_AVAILABLE)
      return;
    check(status);
    std::unique_ptr<AImage, decltype(&AImage_delete)> owner(image,
                                                            AImage_delete);
    uint8_t *data[3];
    int row[3], stride[3], length[3];
    for (int plane = 0; plane < 3; plane++) {
      check(AImage_getPlaneData(image, plane, &data[plane], &length[plane]));
      check(AImage_getPlaneRowStride(image, plane, &row[plane]));
      check(AImage_getPlanePixelStride(image, plane, &stride[plane]));
      if (row[plane] <= 0 || stride[plane] <= 0 ||
          int64_t((1080 >> !!plane) - 1) * row[plane] +
                  int64_t((1920 >> !!plane) - 1) * stride[plane] >=
              length[plane])
        throw std::runtime_error("Invalid Android video geometry");
    }
    pixels.resize(1920 * 1080 * 4);
    for (int y = 0; y < 1080; y++)
      for (int x = 0; x < 1920; x++) {
        int l = 298 * (data[0][y * row[0] + x * stride[0]] - 16);
        int u = data[1][(y / 2) * row[1] + (x / 2) * stride[1]] - 128,
            v = data[2][(y / 2) * row[2] + (x / 2) * stride[2]] - 128;
        auto rgb = [&](int delta) {
          return uint8_t(std::clamp((l + delta + 128) >> 8, 0, 255));
        };
        auto p = pixels.data() + 4 * (y * 1920 + x);
        p[0] = rgb(459 * v);
        p[1] = rgb(-55 * u - 136 * v);
        p[2] = rgb(541 * u);
        p[3] = 255;
      }
  }
};
} // namespace shinki
#endif
