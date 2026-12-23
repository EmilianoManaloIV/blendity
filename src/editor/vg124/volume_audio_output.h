// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../core/audio_out.h"
#include "../../scene/vg124/audio.h"

#include <array>
#include <mutex>

namespace bl::vg124 {

// All decoding, sampling and mixing belongs to the main thread.
bool load_volume_audio(const std::string &root, AudioProject &out, std::string &why);
AudioMix preview_volume_audio(const Scene &scene, const AudioProject &project, const Point &listener);

// One producer and one device callback. The callback never waits for the UI.
class VolumePcm {
 public:
  static constexpr size_t frames = 3072;
  size_t available();
  void append(const std::vector<float> &interleaved);
  void read(float *out, size_t count);
  void clear();

 private:
  std::array<float, frames * 2> samples_{};
  size_t start_ = 0, used_ = 0;
  std::mutex mutex_;
};

class VolumeAudioOutput {
 public:
  AudioProject project;
  bool preview = false;
  double deadline = 0;

  bool audition(const Scene &scene, const Point &listener, std::string &why);
  void tick(const Scene &scene, bool paused);
  void silence();
  bool is_open() const { return stream_.is_open(); }

 private:
  AudioState state_;
  VolumePcm pcm_;
  bool failed_ = false;
  audio_out::Stream stream_;  // Destroy before the callback's queue.
};

}  // namespace bl::vg124
