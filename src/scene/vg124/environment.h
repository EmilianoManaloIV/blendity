// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../scene.h"
#include "blend.h"
#include "profiles.h"
#include <array>
#include <functional>

namespace bl::vg124 {

struct EnvironmentSample {
  GroupId group = 0;
  double eye_depth = -1, body_depth = -1;
};

enum class EnvironmentHook { Weather, Surface, Underwater, Buoyancy, Swim };
using EnvironmentHandler = std::function<void(const Profile *)>;

struct EnvironmentFrame {
  EnvironmentSettings settings;
  bool underwater = false, submerged = false;
  std::map<EnvironmentHook, BindingStatus> hooks;
};

// One mixer per eye/body pair. Handlers receive continuous effective values and
// nullptr to restore. They must not retain pointers, throw or re-enter the mixer.
class EnvironmentMixer {
 public:
  EnvironmentMixer() = default;
  EnvironmentMixer(const EnvironmentMixer &) = delete;
  EnvironmentMixer &operator=(const EnvironmentMixer &) = delete;
  ~EnvironmentMixer() { reset(); }
  bool bind(EnvironmentHook hook, const Profile &identity, EnvironmentHandler handler);
  void reset();
  EnvironmentFrame step(const Model &model, const ProfileCatalog &catalog,
                        const std::vector<EnvironmentSample> &samples, double eye_y, double body_y,
                        double dt, const EnvironmentSettings &baseline);

 private:
  using Key = std::pair<EnvironmentHook, std::string>;
  std::map<Key, EnvironmentHandler> handlers_;
  std::map<EnvironmentHook, std::string> active_;
  std::array<BlendState, 5> channels_;
};

} // namespace bl::vg124
