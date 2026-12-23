// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../bridges/unreal/BlendityLiveLink/Source/BlendityVolumes/Public/BlendityVisit.h"
#include "../../bridges/unreal/BlendityLiveLink/Source/BlendityVolumes/Public/BlendityBoxDepth.h"
#include <limits>

void run_vg124_1045_tests() {
  using blendity_volume::Change;
  using blendity_volume::Visit;

  // 1009 lobby trace in metres. The shared face at x=4 must not dim either hook.
  using blendity_volume::BlendBox;
  using blendity_volume::union_depth;
  std::vector<BlendBox> rooms{{{0, 0, 0}, {4, 4, 4}}, {{4, 0, 0}, {8, 4, 4}}};
  const double x[] = {-1, .5, 2, 3.75, 4, 4.25, 7.5, 9};
  const double weights[] = {0, .5, 1, 1, 1, 1, .5, 0};
  const Change events[] = {Change::None, Change::Enter, Change::Stay, Change::Stay,
                           Change::Stay, Change::Stay, Change::Stay, Change::Exit};
  Visit lobby;
  for (int i = 0; i < 8; ++i) {
    const float depth = float(union_depth({x[i], 2, 2}, rooms));
    CHECK(lobby.advance(depth, 1, 1, 0, 1) == events[i]);
    CHECK_NEAR(lobby.amount(), weights[i], 1e-6);
  }

  // Only half the seam is covered. On the broad side the nearest edge can be diagonal.
  rooms[1].max[1] = 2;
  CHECK_NEAR(union_depth({4, 1.5, 2}, rooms), .5, 1e-6);
  CHECK_NEAR(union_depth({3.7, 1.6, 2}, rooms), .5, 1e-6);
  CHECK_NEAR(union_depth({4, 3, 2}, rooms), 0, 1e-6);
  CHECK(union_depth({4.1, 3, 2}, rooms) < 0);

  // End-of-step depths after the Unreal proxy pass. A and B touch at zero.
  Visit pawn, other;
  auto sample = [&](float a, float b) {
    return pawn.advance(std::max(a, b), 1, 0, 0, 0);
  };
  CHECK(sample(-1, -1) == Change::None);
  CHECK(sample(1, -1) == Change::Enter);
  CHECK(sample(0, 0) == Change::Stay);
  CHECK(pawn.amount() == 1);
  CHECK(sample(-1, 1) == Change::Stay);
  CHECK(sample(1, -1) == Change::Stay);
  CHECK(other.advance(1, 1, 0, 0, 0, true) == Change::Stay);
  CHECK(sample(-1, -1) == Change::Exit);
  CHECK(sample(-1, -1) == Change::None);
  CHECK(pawn.amount() == 0 && other.amount() == 1);
  CHECK(other.advance(1, 1, 0, 0, 0, false, true) == Change::Cancel);
  CHECK(other.amount() == 0);
  CHECK(other.advance(-1, 1, 0, 0, 0) == Change::None);

  // Re-enter during a fade. Retain the envelope and use the new spatial depth.
  CHECK(pawn.advance(1, .5f, 2, 1, .5f) == Change::Enter);
  CHECK_NEAR(pawn.amount(), .125, 1e-6);
  CHECK(pawn.advance(-1, .5f, 2, 1, .25f) == Change::Exit);
  CHECK_NEAR(pawn.amount(), .0625, 1e-6);
  CHECK(pawn.advance(3, .5f, 2, 1, .25f) == Change::Enter);
  CHECK_NEAR(pawn.amount(), .25, 1e-6);
  CHECK(pawn.advance(3, 2, 2, 1, 5) == Change::Stay);
  CHECK(pawn.amount() == 1);
  CHECK(pawn.advance(std::numeric_limits<float>::quiet_NaN(), 1, 0, 1, 0) == Change::Cancel);
  CHECK(pawn.amount() == 0);
  CHECK(pawn.advance(1, std::numeric_limits<float>::infinity(), 0, 0, 1) == Change::None);
  CHECK(sample(1, -1) == Change::Enter);

  // Trigger flags apply to bound handlers only. A missed callback consumes no visit or cooldown.
  blendity_volume::Trigger policy;
  blendity_volume::TriggerClock gate;
  CHECK(gate.allow(policy, Change::Enter, 0, true));
  CHECK(!gate.allow(policy, Change::Stay, 1, true));
  CHECK(gate.allow(policy, Change::Exit, 2, true));
  CHECK(!gate.allow(policy, Change::Cancel, 3, true));
  CHECK(!gate.allow(policy, Change::None, 4, true));
  policy.enter = policy.exit = false;
  policy.stay = true;
  CHECK(!gate.allow(policy, Change::Enter, 5, true));
  CHECK(gate.allow(policy, Change::Stay, 6, true));
  CHECK(!gate.allow(policy, Change::Exit, 7, true));

  policy.enter = policy.exit = policy.once = true;
  policy.cooldown = 2;
  CHECK(!gate.allow(policy, Change::Enter, 8, false));
  CHECK(gate.allow(policy, Change::Stay, 8.5, true));
  CHECK(!gate.allow(policy, Change::Stay, 11, true));
  CHECK(!gate.allow(policy, Change::Exit, 12, true));
  CHECK(gate.allow(policy, Change::Enter, 13, true));
  CHECK(!gate.allow(policy, Change::Exit, 13.5, true));
  CHECK(!gate.allow(policy, Change::Enter, 14, true));
  CHECK(!gate.allow(policy, Change::Stay, 14.99, true));
  CHECK(gate.allow(policy, Change::Stay, 15, true));
}
