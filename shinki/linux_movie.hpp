#pragma once
#ifdef SHINKI_AV
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libswscale/swscale.h>
}
namespace shinki {
struct NativeMovie {
  AVFormatContext *source = nullptr;
  AVCodecContext *decoder = nullptr;
  AVFrame *image = nullptr;
  AVPacket *packet = nullptr;
  SwsContext *sws = nullptr;
  std::vector<uint8_t> pixels;
  uint64_t duration = 0, serial = 0, position = 0, clock = 0;
  bool eof = false, drain = false;
  int index = -1;
  static void check(int r) {
    if (r < 0)
      throw std::runtime_error("NativeMovie decode " + std::to_string(r));
  }
  explicit NativeMovie(const std::filesystem::path &file) {
    try {
      check(avformat_open_input(&source, file.c_str(), nullptr, nullptr));
      check(avformat_find_stream_info(source, nullptr));
      const AVCodec *codec = nullptr;
      index =
          av_find_best_stream(source, AVMEDIA_TYPE_VIDEO, -1, -1, &codec, 0);
      check(index);
      decoder = avcodec_alloc_context3(codec);
      image = av_frame_alloc();
      packet = av_packet_alloc();
      if (!image || !packet || !decoder)
        throw std::bad_alloc();
      check(avcodec_parameters_to_context(decoder,
                                          source->streams[index]->codecpar));
      decoder->thread_count = 2;
      check(avcodec_open2(decoder, codec, nullptr));
      if (source->duration <= 0 || decoder->width != 1920 ||
          decoder->height != 1080)
        throw std::runtime_error("Invalid opening movie");
      duration = source->duration / 1000;
    } catch (...) {
      close();
      throw;
    }
  }
  void close() {
    sws_freeContext(sws);
    av_frame_free(&image);
    av_packet_free(&packet);
    avcodec_free_context(&decoder);
    avformat_close_input(&source);
  }
  ~NativeMovie() { close(); }
  void seek(uint64_t ms, uint64_t gen) {
    check(av_seek_frame(source, -1, ms * 1000, AVSEEK_FLAG_BACKWARD));
    avcodec_flush_buffers(decoder);
    position = 0;
    clock = ms;
    pixels.clear();
    eof = drain = false;
    serial = gen;
  }
  void step(uint64_t elapsed) {
    clock = std::min(duration, clock + elapsed);
    for (int i = 0; i < 96 && !eof &&
                    (pixels.empty() || position < clock || clock == duration);
         i++) {
      int status = avcodec_receive_frame(decoder, image);
      if (status == AVERROR_EOF) {
        eof = true;
        break;
      }
      if (status == AVERROR(EAGAIN)) {
        int result = av_read_frame(source, packet);
        if (result == AVERROR_EOF && !drain) {
          drain = true;
          check(avcodec_send_packet(decoder, nullptr));
          continue;
        }
        check(result);
        if (packet->stream_index == index)
          check(avcodec_send_packet(decoder, packet));
        av_packet_unref(packet);
        continue;
      }
      check(status);
      auto pts = av_rescale_q(image->best_effort_timestamp,
                              source->streams[index]->time_base, {1, 1000});
      position = std::max<int64_t>(0, pts);
      if (position < clock)
        continue;
      sws = sws_getCachedContext(
          sws, image->width, image->height, (AVPixelFormat)image->format, 1920,
          1080, AV_PIX_FMT_RGBA, SWS_BILINEAR, nullptr, nullptr, nullptr);
      if (!sws)
        throw std::runtime_error("Video colorspace");
      pixels.resize(1920 * 1080 * 4);
      uint8_t *planes[] = {pixels.data(), nullptr, nullptr, nullptr};
      int strides[] = {7680, 0, 0, 0};
      check(sws_scale(sws, image->data, image->linesize, 0, image->height,
                      planes, strides));
    }
  }
};
} // namespace shinki
#endif
