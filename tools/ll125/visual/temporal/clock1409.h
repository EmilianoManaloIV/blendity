// SPDX-License-Identifier: GPL-2.0-or-later
// Included only in the disposable CPU Path overlay.
#pragma once
#include "../../../../src/render/pathtracer.h"
#include "../../../../src/editor/ll125/mansion_sender.h"
#include <cstdlib>

namespace bl::clock1409 {

struct Sample {
  float seconds, lane, tag;
  int hits = 0;
};
inline thread_local Sample *active = nullptr;

// Called at a real Path surface hit. Use the normal unlit emission integrator.
inline void shade(SurfaceSample &s) {
  auto &input = *active;
  ++input.hits;
  const float r = 0.125f + input.seconds * 0.5f + input.lane / 64.0f;
  s.unlit = true;
  s.albedo = Vec3(0.0f);
  s.emission = Vec3(r, 1.0f - r, input.tag);
}

inline void probe(const PathTracer &pt, const Ray &ray, float seconds, const std::string &id) {
  using mansion::require;
  const char *root = std::getenv("BLENDITY_MANSION_RUN");
  require(root && *root && !active && mansion::nonce(id) && pt.settings().centered_reference &&
          (seconds == 0.0f || seconds == 66.0f / 60.0f), "invalid Path clock probe");
  const auto folder = std::filesystem::u8path(root) / (seconds == 0.0f ? "0" : "66");
  std::string data = "T1409/1 sender " + id + "\n";
  static_assert(sizeof(float) == 4);
  auto append = [&](float value) { data.append(reinterpret_cast<const char *>(&value), sizeof(value)); };
  for (float time : {seconds, seconds == 0.0f ? 1.1f : 0.0f, 0.375f, seconds}) {
    append(time);
    for (int lane = 0; lane < 8; ++lane) {
      const auto code = std::stoul(id.substr(4 * lane, 4), nullptr, 16);
      Sample input{time, float(lane), float(code) / 65536.0f};
      uint32_t rng = PTSettings::path_seed;
      uint64_t rays = 0;
      Vec3 rgb;
      {
        struct Restore { ~Restore() { active = nullptr; } } restore;
        active = &input;
        rgb = pt.incoming_radiance(ray, rng, rays);
      }
      require(input.hits == 1 && rays > 0, "missing Path clock surface");
      append(rgb.x);
      append(rgb.y);
      append(rgb.z);
    }
  }
  mansion::publish(folder / "sender-clock.bin", data);
}
} // namespace bl::clock1409
