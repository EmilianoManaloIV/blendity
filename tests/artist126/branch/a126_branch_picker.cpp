// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/branch/a126_branch_picker.h"

namespace branch = bl::artist126::branch;

namespace {

std::vector<branch::Branch> picker_branches() {
  const std::string long_name = std::string("locations/") + std::string(120, 'a') + u8"/caf\u00e9";
  return {
      {"refs/heads/main", "main", "main-tip", "origin/main", false, true, true, {{2, 3}}},
      {"refs/heads/rooms", "rooms", "local-tip", {}, false, false, true, {}},
      {"refs/remotes/origin/rooms", "rooms", "remote-tip", {}, true, false, true, {}},
      {"refs/heads/" + long_name, long_name, "long-tip", {}, false, false, true, {}},
      {"refs/remotes/origin/HEAD", "HEAD", "remote-head", {}, true, false, false, {}},
  };
}

struct PickerFrames {
  ui::Context u;
  Image image;
  branch::PickerView view;
  std::vector<branch::Branch> branches = picker_branches();
  Recti area{0, 0, 270, 460};
  std::string picked;
  double now = 0;
  bool clean = true;
  int back_count = 0;

  PickerFrames() {
    u.record_buttons = true;
    image.resize(area.w, area.h);
  }

  void frame(int key = 0, const std::string &text = {}, const Recti &focus = {}) {
    u.in = {};
    if (key != 0) u.in.key_pressed[key] = true;
    u.in.text = text;
    u.begin_frame(&image, now += 1.0 / 60.0);
    if (!focus.empty()) u.focus_first_in(focus);
    branch::draw_picker(u, area, view, branches, true, clean, [&] { ++back_count; },
                        [](const std::string &) {}, [&](const branch::Branch &row) { picked = row.ref; });
    u.end_frame();
  }

  Recti search_rect() const {
    const auto field = std::find_if(u.controls.begin(), u.controls.end(), [](const ui::Context::ControlRec &c) {
      return c.label == "Search branches";
    });
    return field == u.controls.end() ? Recti{} : field->r;
  }
};

}  // namespace

void test_a126_branch_picker() {
  test("Branch picker groups preserve local, remote, recent and favorite identities", [] {
    const auto branches = picker_branches();
    branch::Picker picker;
    const auto locals = picker.matches(branches, branch::Group::Local);
    const auto remotes = picker.matches(branches, branch::Group::Remote);
    CHECK((locals == std::vector<const branch::Branch *>{&branches[0], &branches[1], &branches[3]}));
    CHECK((remotes == std::vector<const branch::Branch *>{&branches[2], &branches[4]}));
    CHECK(branch::branch_tracking_label(branches[0]) == "Ahead 2, behind 3");

    picker.toggle_favorite(branches[2].ref);
    picker.toggle_favorite(branches[1].ref);
    picker.toggle_favorite("refs/heads/removed");
    CHECK((picker.matches(branches, branch::Group::Favorites) ==
           std::vector<const branch::Branch *>{&branches[2], &branches[1]}));
    picker.toggle_favorite(branches[2].ref);
    CHECK(!picker.is_favorite(branches[2].ref));
    CHECK(picker.is_favorite(branches[1].ref));

    picker.record_visit(branches[1].ref);
    picker.record_visit(branches[2].ref);
    picker.record_visit(branches[1].ref);
    CHECK((picker.matches(branches, branch::Group::Recent) ==
           std::vector<const branch::Branch *>{&branches[1], &branches[2]}));
    picker.filter = "ROOMS";
    CHECK(picker.matches(branches, branch::Group::Local) == std::vector<const branch::Branch *>{&branches[1]});
    CHECK(picker.matches(branches, branch::Group::Remote) == std::vector<const branch::Branch *>{&branches[2]});
    picker.filter = u8"caf\u00e9";
    CHECK(picker.matches(branches, branch::Group::Local) == std::vector<const branch::Branch *>{&branches[3]});
    picker.filter = "nonexistent";
    CHECK(picker.matches(branches, branch::Group::Local).empty());
    CHECK(picker.matches(branches, branch::Group::Favorites).empty());
    CHECK(picker.matches({}, branch::Group::Recent).empty());
  });

  test("Branch picker keyboard search selects the full long ref", [] {
    PickerFrames picker;
    picker.frame();
    CHECK(picker.u.button_rects.count("Current  main  Ahead 2, behind 3") == 1);
    const auto search = picker.search_rect();
    CHECK(!search.empty());
    picker.frame(0, {}, search);
    picker.frame(0, u8"caf\u00e9");
    CHECK(picker.view.model.filter == u8"caf\u00e9");
    CHECK(picker.u.button_rects.count("Switch to rooms") == 0);
    const auto &long_branch = picker.branches[3];
    CHECK(picker.u.button_rects.count("Switch to " + long_branch.name) == 1);
    const bool full_ref_available = std::any_of(picker.u.tooltip_texts.begin(), picker.u.tooltip_texts.end(),
        [&](const auto &tooltip) { return tooltip.second.find(long_branch.ref) != std::string::npos; });
    CHECK(full_ref_available);

    picker.frame(platform::KEY_TAB);  // Local branches section.
    picker.frame(platform::KEY_TAB);  // Matched branch row.
    picker.frame(platform::KEY_ENTER);
    CHECK(picker.picked == long_branch.ref);
    CHECK(picker.back_count == 0);
  });

  test("Branch picker cancels keyboard edits and refuses switches with local changes", [] {
    PickerFrames picker;
    picker.clean = false;
    picker.frame();
    const auto search = picker.search_rect();
    picker.frame(0, {}, search);
    picker.frame(0, "rooms");
    picker.frame(platform::KEY_ESCAPE);
    CHECK(picker.view.model.filter.empty());
    CHECK(picker.picked.empty());
    CHECK(!picker.u.disabled_reasons["Switch to rooms"].empty());

    picker.frame(0, {}, search);
    picker.frame(0, "rooms");
    picker.frame(platform::KEY_TAB);
    picker.frame(platform::KEY_TAB);
    picker.frame(platform::KEY_ENTER);
    CHECK(picker.picked.empty());
    CHECK(picker.u.button_rects.count("Track origin/rooms") == 1);
  });
}
