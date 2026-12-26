// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace bl {
class GameObject;
}

namespace bl::artist126::components {

struct ReviewRow {
  uint64_t id = 0;
  std::string name;
  std::string reason;
};

struct Review {
  std::string name;
  uint64_t source = 0;
  std::size_t compatible = 0;
  std::vector<ReviewRow> rows;
  uint64_t scene = 0;
  uint64_t revision = 0;
  std::size_t index = 0;
  std::size_t source_position = 0;
};

Review review(const std::vector<GameObject *> &targets, const std::string &name,
              uint64_t scene, uint64_t revision, bool locked, uint64_t source = 0,
              std::size_t index = 0, const std::vector<uint64_t> &locked_ids = {});

// The caller resolves the current selection and records one Undo step when this returns true.
bool apply_review(const Review &plan, const std::vector<GameObject *> &targets,
                  uint64_t scene, uint64_t revision, bool locked, bool confirmed,
                  const std::vector<uint64_t> &locked_ids = {});

}  // namespace bl::artist126::components
