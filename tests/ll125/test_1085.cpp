// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/editor/ll125/ll125_bake_ui.h"

namespace {
using namespace bl::ll125;

BakeUiRoom hall() {
  BakeUiRoom room;
  room.owner = "house/hall";
  room.scope = "project/session/selection/13";
  room.name = "Hall";
  room.source = "Blendity";
  auto &r = room.request;
  r.mode = BakeMode::Blendity;
  r.ready = r.static_gi = r.uv2 = r.atlas = r.shader = r.composition = r.source = true;
  r.width = 512;
  r.height = 256;
  r.source_ms = 3200;
  return room;
}

bool shows(const BakeUiView &view, const char *text) {
  for (const auto &line : view.lines)
    if (line.find(text) != std::string::npos) return true;
  return false;
}
}  // namespace

void run_ll125_1085_tests() {
  using namespace bl::ll125;
  test("Bake inspector explains mixed selection and reveals skipped owner", [] {
    BakeUiState state;
    auto a = hall(), b = hall();
    a.request.current = true;
    a.stale = "Emitter moved";
    b.name = "Kitchen";
    b.owner = "house/kitchen";
    b.request.uv2 = false;
    auto view = inspect_bake(a, state);
    CHECK(view.enabled && view.route == BakeRoute::Source);
    CHECK(shows(view, "Hall") && shows(view, "Blendity") && shows(view, "UV2 ready"));
    CHECK(shows(view, "512 x 256") && shows(view, "Emitter moved") && shows(view, "3200 ms"));
    CHECK(!a.job.active() && a.request.current);
    view = inspect_bake(b, state);
    CHECK(!view.enabled && shows(view, "Kitchen") && shows(view, "Skipped") && shows(view, "UV2"));
    CHECK(bake_ui_click(b, state, BakeUiClick::Begin).kind == BakeUiKind::None);
    auto reveal = bake_ui_click(b, state, BakeUiClick::Reveal);
    CHECK(reveal.kind == BakeUiKind::Reveal && reveal.owner == b.owner && reveal.scope == b.scope);
    auto start = bake_ui_click(a, state, BakeUiClick::Begin);
    CHECK(start.kind == BakeUiKind::Start && start.owner == a.owner && !start.replace);
    a.stale.clear();
    a.request.flags = 4;
    CHECK(shows(inspect_bake(a, state), "Suppress matching direct"));
    CHECK(bake_ui_click(a, state, BakeUiClick::Begin).kind == BakeUiKind::Import);
    a.request.flags = 0;
    CHECK(shows(inspect_bake(a, state), "keep direct lights live"));
  });

  test("Bake replacement is explicit, scoped and single-use", [] {
    BakeUiState state;
    auto room = hall();
    auto &r = room.request;
    r.protected_bake = r.replace_confirmed = r.native = r.durable = true;
    r.mode = BakeMode::Automatic;
    CHECK(!inspect_bake(room, state).enabled);
    r.mode = BakeMode::Destination;
    CHECK(shows(inspect_bake(room, state), "Authored"));
    CHECK(bake_ui_click(room, state, BakeUiClick::Confirm).kind == BakeUiKind::None);
    auto review = [&] {
      CHECK(bake_ui_click(room, state, BakeUiClick::Begin).kind == BakeUiKind::None);
      CHECK(inspect_bake(room, state).confirming);
    };
    review();
    bake_ui_click(room, state, BakeUiClick::Back);
    CHECK(!inspect_bake(room, state).confirming);
    review();
    auto other = room;
    other.owner = "house/den";
    CHECK(bake_ui_click(other, state, BakeUiClick::Confirm).kind == BakeUiKind::None);
    review();
    room.scope = "project/reconnected/selection/14";
    CHECK(bake_ui_click(room, state, BakeUiClick::Confirm).kind == BakeUiKind::None);
    review();
    r.mode = BakeMode::Blendity;
    CHECK(bake_ui_click(room, state, BakeUiClick::Confirm).kind == BakeUiKind::None);
    review();
    const auto action = bake_ui_click(room, state, BakeUiClick::Confirm);
    CHECK(action.replace && action.kind == BakeUiKind::Start && action.route == BakeRoute::Source);
    CHECK(bake_ui_click(room, state, BakeUiClick::Confirm).kind == BakeUiKind::None);
  });

  test("Bake route selection alone cannot replace protected lighting", [] {
    BakeUiState state;
    auto room = hall();
    room.request.mode = BakeMode::Automatic;
    room.request.native = room.request.durable = room.request.protected_bake = true;
    CHECK(bake_ui_click(room, state, BakeUiClick::Destination).kind == BakeUiKind::None);
    CHECK(!inspect_bake(room, state).confirming);
    CHECK(bake_ui_click(room, state, BakeUiClick::Begin).kind == BakeUiKind::None);
    CHECK(inspect_bake(room, state).confirming);
    auto action = bake_ui_click(room, state, BakeUiClick::Confirm);
    CHECK(action.replace && action.kind == BakeUiKind::Start && action.mode == BakeMode::Destination);
    CHECK(action.route == BakeRoute::Destination && room.request.mode == BakeMode::Automatic);
  });

  test("Bake cancellation targets active job and retains previous lighting", [] {
    BakeUiState state;
    auto room = hall();
    room.job = bl::ll125::BakeJob(BakeResult{34, false, true});
    CHECK(room.job.start(91, room.request, {BakeStart::Manual}));
    CHECK(room.job.progress(91, 44));
    const auto view = inspect_bake(room, state);
    CHECK(!view.enabled && shows(view, "44%"));
    CHECK(bake_ui_click(room, state, BakeUiClick::Begin).kind == BakeUiKind::None);
    auto cancel = bake_ui_click(room, state, BakeUiClick::Cancel);
    CHECK(cancel.kind == BakeUiKind::Cancel && cancel.job == 91 && cancel.scope == room.scope);
    CHECK(room.job.stop(cancel.job, BakePhase::Cancelled));
    CHECK(room.job.result().asset == 34 && room.job.result().visible);
    CHECK(shows(inspect_bake(room, state), "Cancelled"));
    CHECK(bake_ui_click(room, state, BakeUiClick::Cancel).kind == BakeUiKind::None);
    room.skip = "Worker unavailable";
    CHECK(!inspect_bake(room, state).enabled && shows(inspect_bake(room, state), "Worker unavailable"));
    room.skip.clear();
    room.request.ready = false;
    CHECK(!inspect_bake(room, state).enabled);
    room.request.ready = true;
    room.scope.clear();
    CHECK(bake_ui_click(room, state, BakeUiClick::Begin).kind == BakeUiKind::None);
  });
}
