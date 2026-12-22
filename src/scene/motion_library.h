// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "animation.h"
#include <string>
#include <vector>

namespace bl::motions {
struct Key {
  int part, axis, frame;
  float degrees;
};
struct Move {
  std::string name, category, source, license;
  int frames = 0;  // fixed 30 Hz
  float travel = 0;
  std::vector<Key> keys;
  size_t bytes = 0;
  bool bundled = false;
};
std::vector<Move> starters();
bool matches(const Move &m, const std::string &search);
bool parse(const std::string &data, Move &m);
std::string packet(const Move &m);
std::vector<Move> installed(const std::string &project);
bool install(const std::string &project, const std::string &data, std::string &message);
struct Audition {
  std::unique_ptr<Scene> scene;
  GameObject *target = nullptr;
  AnimationClip clip;
  std::string mapping;
  std::vector<std::pair<GameObject *,GameObject *>> links;
  Vec3 center;
  float scale = 1;
};
// A null scene requests the neutral mannequin.
GameObject *mannequin(Scene &scene, const std::string &name);
bool audition(const Move &move, const Scene *source, uint64_t target, bool in_place, Audition &out, std::string &message);
bool save_new_clip(const std::string &project, const AnimationClip &clip, std::string &path);
}  // namespace bl::motions
