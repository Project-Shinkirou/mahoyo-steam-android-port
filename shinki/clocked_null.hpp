#pragma once
#include "shinki_emu.h"
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
struct ClockedNull {
  std::mutex mutex;
  std::condition_variable signal;
  uint64_t accepted = 0, played = 0;
  bool cancelled = false;
  float peak = 0;
  using Clock = std::chrono::steady_clock;
  Clock::time_point deadline = Clock::now();
  static int output(void *ptr, const float *data, size_t n) {
    auto &self = *static_cast<ClockedNull *>(ptr);
    std::vector<float> packet(data, data + 2 * n);
    std::unique_lock lock(self.mutex);
    if (self.cancelled)
      return ShinkiEmuCANCELLED;
    self.accepted += n;
    for (float sample : packet)
      self.peak = std::max(self.peak, std::abs(sample));
    self.deadline = std::max(self.deadline, Clock::now()) +
                    std::chrono::nanoseconds(n * 1000000000ULL / 48000);
    self.signal.wait_until(lock, self.deadline, [&] { return self.cancelled; });
    if (self.cancelled)
      return ShinkiEmuCANCELLED;
    self.played += n;
    return 0;
  }
  static int flush(void *ptr) {
    auto &self = *static_cast<ClockedNull *>(ptr);
    std::lock_guard lock(self.mutex);
    self.deadline = Clock::now();
    return 0;
  }
  static int progress(void *ptr, ShinkiEmuAudioProgressV1 *value) {
    auto &self = *static_cast<ClockedNull *>(ptr);
    std::lock_guard lock(self.mutex);
    *value = {self.accepted, self.played};
    return 0;
  }
  static void cancel(void *ptr) {
    auto &self = *static_cast<ClockedNull *>(ptr);
    std::lock_guard lock(self.mutex);
    self.cancelled = true;
    self.signal.notify_all();
  }
};
