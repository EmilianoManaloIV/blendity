// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../scene/vg124/model.h"
#include "../../scene/vg124/profiles.h"
#include <functional>
#include <unordered_set>
#include <utility>

namespace bl {
class Editor;
struct Recti;
namespace ui {
class Context;
}
namespace vg124 {

struct BrowserMember {
  std::string owner;
  std::vector<std::pair<float, float>> spans;
};

struct BrowserRow {
  GroupId id = 0;
  std::string search, purpose;
  size_t missing = 0;
  std::vector<std::pair<float, float>> spans;
  bool unique = false;
};

struct BrowserState {
  std::string query;
  GroupId solo = 0;
  std::unordered_set<GroupId> hidden;
  std::vector<BrowserRow> rows;
  std::vector<size_t> matches;

  bool visible(GroupId id) const;
  bool toggle_enabled(Model &model, size_t index);
  // Returns true when the viewport should reset.
  bool refresh(const Model &, const ProfileCatalog &, Id scene, Id edit, bool slice, float y,
               const std::function<BrowserMember(const Member &)> &resolve);
  std::pair<int, int> range(int offset, int height, int stride) const;

 private:
  bool ready_ = false, slice_ = false;
  float y_ = 0;
  Id scene_ = 0, edit_ = 0, revision_ = 0;
  std::string query_;
};

void draw_browser(Editor &, ui::Context &, Recti, BrowserState &);
}  // namespace vg124
}  // namespace bl
