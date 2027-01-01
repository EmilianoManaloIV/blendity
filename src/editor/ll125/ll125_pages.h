// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../../scene/ll125/ll125_atlas.h"
#include "../export_results.h"
#include <map>
#include <set>

namespace bl {
struct LightingData;
namespace ll125 {

struct BakeOwner {
  uint64_t owner;
  int page;
  AtlasBinding binding;
};

struct BakeDelta {
  uint64_t generation = 0;
  std::map<uint64_t, std::vector<uint8_t>> pages, bindings;
  std::vector<uint64_t> clears;
  // Sender-only independent manifest. Never added to the BAP1 wire.
  std::map<int, uint64_t> page_content;
  std::map<int, export_results::Result> results;
};

// One serialized worker per negotiated peer/scene/session. Supply a complete
// eligible snapshot, with current mesh, placement and lighting already verified.
// Stage pages before applying bindings atomically. Fence all delivery (including
// clears) by session and generation. Confirm only after successful application.
class BakeTransfer {
 public:
  bool prepare(const LightingData &data, const std::vector<BakeOwner> &owners,
               bool direction, bool mask, BakeDelta &out, bool complete = false,
               const export_preferences::Fields &lightmap = {});
  bool confirm(uint64_t generation);

 private:
  struct Snapshot {
    std::map<uint64_t, std::vector<uint8_t>> bindings;
    std::set<uint64_t> pages;
    std::map<uint64_t, int> indices;
  };
  Snapshot known_, pending_;
  std::set<uint64_t> uncertain_;
  uint64_t generation_ = 0;
  bool awaiting_ = false;
};

}  // namespace ll125
}  // namespace bl
