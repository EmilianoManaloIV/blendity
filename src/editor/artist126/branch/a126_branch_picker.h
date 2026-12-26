// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace bl { struct Recti; }
namespace bl::ui { class Context; }

namespace bl::artist126::branch {

struct Branch {
  std::string ref, name, oid, upstream;
  bool remote = false, current = false, selectable = false;
  std::optional<std::pair<unsigned, unsigned>> tracking;  // Ahead, behind upstream.
};

enum class Group { Favorites, Recent, Local, Remote };

struct Picker {
  std::string filter, create_name;
  std::vector<std::string> favorites, recent;

  bool is_favorite(std::string_view ref) const;
  void toggle_favorite(const std::string &ref);
  void record_visit(const std::string &ref);
  std::vector<const Branch *> matches(const std::vector<Branch> &branches, Group group) const;
};

struct PickerView {
  Picker model;
  std::array<bool, 4> expanded{false, false, true, true};
  std::array<size_t, 4> pages{};
};

std::string branch_tracking_label(const Branch &branch);
void draw_picker(ui::Context &u, const Recti &area, PickerView &state,
                 const std::vector<Branch> &branches, bool has_head, bool clean,
                 const std::function<void()> &back,
                 const std::function<void(const std::string &)> &create,
                 const std::function<void(const Branch &)> &switch_to);

}  // namespace bl::artist126::branch
