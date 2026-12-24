#include <algorithm>
#include <filesystem>
#include <stdexcept>
#include <vector>
#pragma once
#ifdef _WIN32
#include <filesystem>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <stdexcept>
#include <vector>
#include <windows.h>
#include <wrl/client.h>
namespace shinki {
using Microsoft::WRL::ComPtr;
struct SeekReader {
  static void check(HRESULT hr) {
    if (FAILED(hr))
      throw std::runtime_error("Media Foundation " +
                               std::to_string(uint32_t(hr)));
  }
  struct Platform {
    bool owned = false;
    Platform() {
      HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
      owned = SUCCEEDED(hr);
      if (hr != RPC_E_CHANGED_MODE)
        check(hr);
      hr = MFStartup(MF_VERSION);
      if (FAILED(hr) && owned)
        CoUninitialize();
      check(hr);
    }
    ~Platform() {
      MFShutdown();
      if (owned)
        CoUninitialize();
    }
  } platform;
  ComPtr<IMFSourceReader> reader;
  std::vector<uint8_t> pixels;
  uint64_t duration = 0, serial = 0, position = 0, clock = 0;
  bool eof = false;
  LONG stride = 0;
  explicit SeekReader(const std::filesystem::path &source) {
    ComPtr<IMFAttributes> options;
    check(MFCreateAttributes(&options, 1));
    check(options->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE));
    check(MFCreateSourceReaderFromURL(source.c_str(), options.Get(), &reader));
    ComPtr<IMFMediaType> type;
    check(MFCreateMediaType(&type));
    check(type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video));
    check(type->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32));
    check(reader->SetCurrentMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM,
                                      nullptr, type.Get()));
    type.Reset();
    check(reader->GetCurrentMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM,
                                      &type));
    UINT32 w, h;
    check(MFGetAttributeSize(type.Get(), MF_MT_FRAME_SIZE, &w, &h));
    if (w != 1920 || h != 1080)
      throw std::runtime_error("Expected 1080p opening");
    UINT32 pitch = 0;
    if (SUCCEEDED(type->GetUINT32(MF_MT_DEFAULT_STRIDE, &pitch)))
      stride = LONG(pitch);
    else
      stride = -(1920 * 4);
    if (stride != 7680 && stride != -7680)
      throw std::runtime_error("Opening stride");
    PROPVARIANT v{};
    check(reader->GetPresentationAttribute(MF_SOURCE_READER_MEDIASOURCE,
                                           MF_PD_DURATION, &v));
    if (v.vt == VT_UI8)
      duration = v.uhVal.QuadPart / 10000;
    PropVariantClear(&v);
    if (!duration)
      throw std::runtime_error("Opening duration");
  }
  void seek(uint64_t ms, uint64_t generation) {
    PROPVARIANT v{};
    v.vt = VT_I8;
    v.hVal.QuadPart = ms * 10000;
    check(reader->SetCurrentPosition(GUID_NULL, v));
    serial = generation;
    clock = ms;
    position = 0;
    pixels.clear();
    eof = false;
  }
  void step(uint64_t elapsed) {
    clock = std::min(duration, clock + elapsed);
    for (int i = 0; i < 32 && !eof &&
                    (pixels.empty() || position < clock || clock == duration);
         ++i) {
      DWORD flags = 0;
      LONGLONG stamp = 0;
      ComPtr<IMFSample> sample;
      check(reader->ReadSample(MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, nullptr,
                               &flags, &stamp, &sample));
      if (flags & MF_SOURCE_READERF_ENDOFSTREAM) {
        eof = true;
        break;
      }
      if (!sample)
        continue;
      position = stamp < 0 ? 0 : uint64_t(stamp / 10000);
      if (position < clock && i < 31)
        continue;
      ComPtr<IMFMediaBuffer> buffer;
      check(sample->ConvertToContiguousBuffer(&buffer));
      pixels.resize(1920 * 1080 * 4);
      BYTE *raw = nullptr;
      DWORD n = 0;
      check(buffer->Lock(&raw, nullptr, &n));
      if (n < pixels.size()) {
        buffer->Unlock();
        throw std::runtime_error("Truncated RGB frame");
      }
      for (int y = 0; y < 1080; y++) {
        auto dst = pixels.data() + y * 7680;
        auto src = raw + (stride < 0 ? 1079 - y : y) * 7680;
        for (int x = 0; x < 7680; x += 4) {
          dst[x] = src[x + 2];
          dst[x + 1] = src[x + 1];
          dst[x + 2] = src[x];
          dst[x + 3] = 255;
        }
      }
      buffer->Unlock();
    }
  }
};
} // namespace shinki
#endif
