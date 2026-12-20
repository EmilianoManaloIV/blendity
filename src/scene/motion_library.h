// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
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
}  // namespace bl::motions
