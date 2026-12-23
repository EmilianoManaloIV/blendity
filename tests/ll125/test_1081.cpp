// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/editor/ll125/ll125_session.h"
#include "../../src/editor/ll125/ll125_streaming.h"

namespace {
namespace spatial = bl::ll125::streaming;
using bl::ll125::cells::Id;
using bl::ll125::cells::Kind;
using bl::ll125::cells::Ref;
using bl::ll125::cells::Resource;
using spatial::Mode;

Ref prop1081(Id id) { return {Resource::Object, id}; }

bool matches1081(const std::vector<Ref> &actual, std::initializer_list<Ref> expected) {
  if (actual.size() != expected.size()) return false;
  auto it = actual.begin();
  for (Ref ref : expected) {
    if (it->kind != ref.kind || it->id != ref.id) return false;
    ++it;
  }
  return true;
}
} // namespace

void run_ll125_1081_tests() {
  test("Regional preset activation validates the peer, scope and split payload budget", [] {
    Editor editor;
    editor.init_headless(640, 400);
    auto *root = editor.scene().create("Gallery");
    ll125::Sessions sessions;
    sessions.editor_context(&editor, {});
    const auto hello = R"({"t":"client","ll125":"1|peer|ready|assets=1,ack=1,transport=1"})";
    CHECK(!sessions.observe(1, hello, "room").empty());
    CHECK(!sessions.observe(2, R"({"t":"client","ll125":"1|other|ready|transport=1"})", "room").empty());
    if (!sessions.binding(1) || !sessions.binding(2)) return;
    const auto binding = *sessions.binding(1);
    ll125::presets::Preset p;
    p.scope = "room";
    p.scope_id = root->id;
    p.cpu_percent = 25;
    p.memory_mib = 1;
    p.bandwidth_kib_s = 16;
    CHECK(!sessions.preset(2, *sessions.binding(2), p));
    CHECK(!sessions.preset(2, binding, p));
    CHECK(sessions.preset(1, binding, p));
    p.scope = "collection";
    CHECK(sessions.preset(1, binding, p));
    p.scope_id = 0;
    CHECK(!sessions.preset(1, binding, p));
    p.scope = "selected";
    CHECK(sessions.preset(1, binding, p));
    p.scope = "visible";
    CHECK(sessions.preset(1, binding, p));
    p.scope = "cell";
    CHECK(!spatial::cell_id(1000001, 0));
    int x = 0, z = 0;
    CHECK(!spatial::cell_coordinates(1, x, z));
    p.scope_id = spatial::cell_id(-1000000, 1000000);
    CHECK(spatial::cell_coordinates(p.scope_id, x, z) && x == -1000000 && z == 1000000);
    CHECK(sessions.preset(1, binding, p));
    p.cpu_percent = 101;
    CHECK(!sessions.preset(1, binding, p));
    p.cpu_percent = 25;
    const std::string payload(65536, 'x');
    for (int i = 0; i < 8; ++i)
      CHECK(sessions.push(1, binding, "assets", 1, "asset/" + std::to_string(i), 1, payload, false));
    CHECK(!sessions.push(1, binding, "assets", 1, "excess", 1, "x", false));
    CHECK(!sessions.preset(1, binding, {}));
    CHECK(sessions.status().front().bytes == (1u << 19));
  });

  test("Walking and teleporting keep one shared trigger, parent and shadow", [] {
    spatial::Catalog c;
    const Ref mesh{Resource::Asset, 1}, sensor{Resource::Sensor, 1};
    const Ref parent = prop1081(8), shadow = prop1081(9);
    c.nodes[mesh] = {1, {}};
    c.nodes[shadow] = {1, {mesh}};
    c.nodes[parent] = {1, {shadow}};
    c.nodes[sensor] = {1, {parent}};
    for (Id i = 1; i <= 4; ++i) {
      c.nodes[prop1081(i)] = {1, {sensor, parent, mesh}};
      c.members[{Kind::Cell, i}] = {prop1081(i), sensor};
      if (i > 1) c.neighbors[i].push_back(i - 1);
      if (i < 4) c.neighbors[i].push_back(i + 1);
    }

    spatial::Scheduler s;
    auto move_to = [&](Id serial, Id focus, std::set<Id> cells,
                       std::initializer_list<Ref> add, std::initializer_list<Ref> drop) {
      CHECK(s.stage(c, {Mode::Cells, {focus}}, serial));
      const auto *p = s.pending();
      CHECK(p && p->cells == cells);
      CHECK(p && matches1081(p->upsert, add));
      CHECK(p && matches1081(p->retire, drop));
      CHECK(s.commit(serial));
      CHECK(s.resident() == cells.size() + 4);
    };
    const Ref a = prop1081(1), b = prop1081(2), d = prop1081(3), e = prop1081(4);
    move_to(1, 1, {1, 2}, {mesh, shadow, parent, sensor, a, b}, {});
    move_to(2, 2, {1, 2, 3}, {d}, {});
    move_to(3, 3, {1, 2, 3, 4}, {e}, {});
    move_to(4, 4, {2, 3, 4}, {}, {a});
    move_to(5, 1, {1, 2, 3}, {a}, {e});
    CHECK(s.stage(c, {Mode::Cells, {}}, 6));
    CHECK(s.pending() && matches1081(s.pending()->retire, {d, b, a, sensor, parent, shadow, mesh}));
    CHECK(s.commit(6));
    CHECK(s.resident() == 0);
  });

  test("Selection, visibility, collection and room requests use distinct membership", [] {
    spatial::Catalog c;
    const Ref a = prop1081(1), b = prop1081(2);
    c.nodes[a] = c.nodes[b] = {1, {}};
    c.members[{Kind::Collection, 1}] = {b};
    c.members[{Kind::Room, 1}] = {a, b};
    spatial::Scheduler s;
    CHECK(s.stage(c, {Mode::Selected, {1, 1}}, 1));
    CHECK(s.pending() && matches1081(s.pending()->upsert, {a}));
    CHECK(s.commit(1));
    CHECK(s.stage(c, {Mode::Visible, {2}}, 2));
    CHECK(s.pending() && matches1081(s.pending()->upsert, {b}));
    CHECK(s.pending() && matches1081(s.pending()->retire, {a}));
    CHECK(s.commit(2));
    CHECK(s.stage(c, {Mode::Room, {1}}, 3));
    CHECK(s.pending() && matches1081(s.pending()->upsert, {a}));
    CHECK(s.commit(3));
    c.nodes[b].revision++;
    CHECK(s.stage(c, {Mode::Collection, {1}}, 4));
    CHECK(s.pending() && matches1081(s.pending()->upsert, {b}));
    CHECK(s.pending() && matches1081(s.pending()->retire, {a}));
    CHECK(s.commit(4));
  });

  test("Invalid, cancelled and stale transfers preserve the last accepted view", [] {
    spatial::Catalog c;
    const Ref a = prop1081(1), b = prop1081(2);
    c.nodes[a] = {1, {}};
    spatial::Scheduler s;
    const spatial::Request request{Mode::Selected, {1}};
    CHECK(s.stage(c, request, 1));
    CHECK(s.commit(1));
    c.nodes[a] = {2, {b}};
    CHECK(!s.stage(c, request, 2));
    c.nodes[b] = {1, {a}};
    CHECK(!s.stage(c, request, 3));
    CHECK(!s.stage(c, {Mode::Room, {99}}, 4));
    c.nodes[b] = {1, {}};
    CHECK(!s.stage(c, {Mode::Selected, std::vector<Id>(65536, 1)}, 5));
    CHECK(!s.pending() && s.resident() == 1);
    CHECK(s.stage(c, request, 6));
    CHECK(!s.stage(c, {Mode::Selected, {}}, 7));
    CHECK(!s.commit(1));
    CHECK(!s.cancel(1));
    CHECK(s.cancel(6));
    CHECK(!s.stage(c, request, 6));
    CHECK(s.stage(c, request, 8));
    CHECK(!s.commit(6));
    CHECK(s.pending() && matches1081(s.pending()->upsert, {b, a}));
    CHECK(s.resident() == 1);
    CHECK(s.commit(8));
    CHECK(s.resident() == 2);
    c.nodes[a].revision = 1;
    CHECK(!s.stage(c, request, 9));
    c.nodes[a].revision = 2;
    CHECK(s.stage(c, request, 10));
    CHECK(s.pending() && s.pending()->upsert.empty());
    spatial::Scheduler reconnect;
    CHECK(reconnect.stage(c, request, 1));
    CHECK(reconnect.pending() && matches1081(reconnect.pending()->upsert, {b, a}));
    CHECK(reconnect.commit(1));
    CHECK(s.cancel(10));
  });

  test("Cancelled prefetch cannot seed two-hop retention for another move", [] {
    spatial::Catalog c;
    for (Id i = 1; i <= 3; ++i) {
      c.nodes[prop1081(i)] = {1, {}};
      c.members[{Kind::Cell, i}] = {prop1081(i)};
    }
    c.neighbors[1] = {2};
    c.neighbors[2] = {1, 3};
    c.neighbors[3] = {2};
    spatial::Scheduler s;
    CHECK(s.stage(c, {Mode::Cells, {1}}, 1));
    CHECK(s.commit(1));
    CHECK(s.stage(c, {Mode::Cells, {2}}, 2));
    CHECK(s.pending() && matches1081(s.pending()->upsert, {prop1081(3)}));
    CHECK(s.cancel(2));
    CHECK(s.stage(c, {Mode::Cells, {1}}, 3));
    CHECK(!s.commit(2));
    const std::set<Id> expected{1, 2};
    CHECK(s.pending() && s.pending()->cells == expected);
    CHECK(s.pending() && s.pending()->upsert.empty() && s.pending()->retire.empty());
    CHECK(s.commit(3));
    CHECK(s.resident() == 2);
  });

  test("Ten thousand cells unload one thousand repeated props for 100 cycles", [] {
    spatial::Catalog c;
    const Ref mesh{Resource::Asset, 1};
    c.nodes[mesh] = {1, {}};
    for (Id i = 1; i <= 1000; ++i) c.nodes[prop1081(i)] = {1, {mesh}};
    spatial::Request all{Mode::Cells, {}};
    for (Id i = 1; i <= 10000; ++i) {
      c.members[{Kind::Cell, i}] = {prop1081(1 + (i - 1) % 1000)};
      all.ids.push_back(i);
    }
    spatial::Scheduler s;
    for (Id serial = 1; serial <= 199; serial += 2) {
      CHECK(s.stage(c, all, serial));
      CHECK(s.pending() && s.pending()->upsert.size() == 1001 && s.pending()->retire.empty());
      CHECK(s.commit(serial));
      CHECK(s.resident() == 1001);
      CHECK(s.stage(c, {Mode::Cells, {}}, serial + 1));
      CHECK(s.pending() && s.pending()->retire.size() == 1001 && s.pending()->upsert.empty());
      CHECK(s.commit(serial + 1));
      CHECK(!s.pending() && s.resident() == 0);
    }
  });
}
