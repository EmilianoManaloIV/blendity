// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/editor/vg124/browser.h"

namespace {
vg124::BrowserMember mansion_room(const vg124::Member &member) {
  if (member.owner != 4294967301ULL) return {};
  if (member.id == 11) return {"Baked Mansion", {{-2, 0}, {6, 8}}};
  return {"Baked Mansion", {{2, 4}}};
}
}  // namespace

void run_vg124_1022_tests() {
  test("Volume browser finds groups on a shared owner and slices floors without joining gaps", [] {
    vg124::BrowserState view;
    vg124::Model model;
    vg124::ProfileCatalog catalog;
    auto refresh = [&](bool slice = false, float y = 0) {
      view.refresh(model, catalog, 1, 0, slice, y, mansion_room);
    };
    refresh();
    CHECK(view.rows.empty() && view.matches.empty());
    CHECK(!view.toggle_enabled(model, 0));

    model.members.resize(3);
    model.members[0].id = 11;
    model.members[0].label = "Library";
    model.members[1].id = 12;
    model.members[0].owner = model.members[1].owner = 4294967301ULL;
    model.members[2].id = 13;
    model.members[2].owner = 99;  // Unloaded owner.
    model.groups.resize(2);
    auto &quiet = model.groups[0];
    quiet.id = 71;
    quiet.label = "Quiet Rooms";
    quiet.members = {11, 13, 999};
    quiet.profile_keys = {"42"};
    catalog.profiles.resize(1);
    catalog.profiles[0].id = 42;
    catalog.profiles[0].purpose = "audio";
    auto &alarm = model.groups[1];
    alarm.id = 72;
    alarm.label = "Alarm";
    alarm.members = {12};
    alarm.enabled = false;
    ++model.revision;
    refresh();
    CHECK(view.rows.size() == 2);
    if (view.rows.size() != 2) return;
    CHECK(view.rows[0].missing == 2 && view.rows[1].missing == 0);
    CHECK(view.rows[0].purpose.find("audio") != std::string::npos);
    for (const char *term : {"qUIEt", "LIBrarY", "71"}) {
      view.query = term;
      refresh();
      CHECK(view.matches == std::vector<size_t>{0});
    }
    for (const char *term : {"mansion", "4294967301"}) {
      view.query = term;
      refresh();
      CHECK(view.matches == std::vector<size_t>({0, 1}));
    }
    refresh(true, 0);
    CHECK(view.matches == std::vector<size_t>{0});
    refresh(true, 3);
    CHECK(view.matches == std::vector<size_t>{1});
    refresh(true, 6);
    CHECK(view.matches == std::vector<size_t>{0});
    refresh(true, 9);
    CHECK(view.matches.empty());
    view.hidden.insert(71);
    CHECK(!view.visible(71) && view.visible(72));
    view.solo = 71;
    CHECK(view.visible(71) && !view.visible(72));
    view.solo = 0;
    CHECK(!view.visible(71) && view.visible(72));
    CHECK(quiet.enabled && !alarm.enabled);
    CHECK(quiet.members == std::vector<vg124::MemberId>({11, 13, 999}));
  });

  test("Volume browser refuses locked or ambiguous edits and updates renamed rows", [] {
    vg124::BrowserState view;
    vg124::Model model;
    model.groups.resize(2);
    model.groups[0].id = 1;
    model.groups[0].locked = true;
    model.groups[1].id = 2;
    view.refresh(model, {}, 1, 0, false, 0, mansion_room);
    CHECK(!view.toggle_enabled(model, 0));
    CHECK(view.toggle_enabled(model, 1));
    CHECK(model.groups[0].enabled && !model.groups[1].enabled);
    model.groups[0].locked = false;
    model.groups[1].id = 1;
    model.groups[1].label = "Renamed";
    view.query = "renamed";
    view.refresh(model, {}, 1, 1, false, 0, mansion_room);
    CHECK(view.matches == std::vector<size_t>{1});
    CHECK(!view.toggle_enabled(model, 0));
    CHECK(!view.toggle_enabled(model, 1));
    CHECK(model.groups[0].enabled && !model.groups[1].enabled);
  });

  test("Volume browser scrolls deep in a cached list without resolving members again", [] {
    vg124::BrowserState view;
    vg124::Model model;
    model.groups.resize(4096);
    model.members.resize(model.groups.size());
    for (size_t i = 0; i < model.groups.size(); ++i) {
      model.groups[i].id = model.members[i].id = i + 1;
      model.members[i].owner = 4294967301ULL;
      model.groups[i].members = {i + 1};
    }
    int calls = 0;
    auto resolve = [&](const vg124::Member &member) {
      ++calls;
      return mansion_room(member);
    };
    view.refresh(model, {}, 1, 0, false, 0, resolve);
    CHECK(calls > 0);
    calls = 0;
    CHECK(!view.refresh(model, {}, 1, 0, false, 0, resolve));
    auto visible = view.range(4000 * 20 + 5, 100, 20);
    CHECK(visible.first == 4000 && visible.second == 4006);
    CHECK(view.range(4095 * 20, 100, 20).second == 4096);
    CHECK(calls == 0);
    view.refresh(model, {}, 2, 0, false, 0, resolve);
    CHECK(calls > 0);
  });
}
