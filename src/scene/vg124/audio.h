// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../audio.h"
#include "model.h"
#include "profiles.h"

#include <cstddef>

namespace bl {
class Scene;
namespace audio_out { class Stream; }
}

namespace bl::vg124 {

struct AudioProject {
  SoundSet clips;
  std::map<std::string, double> buses;
  // Optional stereo impulse responses keyed by the local clip key.
  std::map<std::string, AudioClipPtr> reverbs;
};

struct AudioMix {
  // Reports audio candidates in the supplied depths or in the current fade-out.
  std::map<GroupId, BindingStatus> status;
  std::map<std::string, double> gains; // Effective clip gains at the end of the block.
  std::vector<float> stereo; // Additive zone output, interleaved left and right.
};

// One per listener output. Assign {} to cancel, including any reverb history.
struct AudioState {
  struct Layer {
    std::string key;
    Id profile = 0;
    int priority = 0;
    double progress = 0, spatial = 0, gain = 0, wet = 0;
    double enter_seconds = 0, exit_seconds = 0;
    bool inside = false;
  };
  struct Voice {
    AudioClipPtr clip, impulse;
    double cursor = 0;
    std::vector<float> kernel, history;
    std::size_t history_next = 0;
  };
  ActorId listener = 0;
  int sample_rate = 0;
  std::map<GroupId, Layer> layers;
  std::map<std::string, Voice> voices;

  // Retire cancelled layers with no surviving listener coverage.
  void cancel_retired(const std::vector<Event> &, const std::map<GroupId, double> &depths);
};

// Depths are the listener's interior union distances in metres. Omit outside groups.
AudioMix mix_audio_zones(AudioState &, const AudioProject &, const ProfileCatalog &, const Model &,
                         const Point &listener, const std::map<GroupId, double> &depths,
                         std::size_t frames, int rate);

AudioMix mix_listener_audio(AudioState &, const AudioProject &, const Scene &, const Point &,
                            std::size_t frames, int rate);
// Main thread. Caller closes the stream on completion or cancellation.
bool audition_audio(audio_out::Stream &, AudioMix mix, int rate, std::string &why);

} // namespace bl::vg124
