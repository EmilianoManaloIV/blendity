// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/deletion/a126_deletion_protected.h"

using namespace bl::artist126::deletion;

void test_a126_deletion_protected()
{
  test("Protected Sync offers Restore or Unlink only for a proven local deletion", [] {
    const Key godot{"project", "main", "room", "godot1", "stairs"};
    const Key unity{"project", "main", "room", "unity1", "stairs"};
    RemovalEvidence evidence{godot, 7, 43, true, true, true, true, true, true, true, true};
    DestinationLedger destinations;
    std::string durable;
    std::vector<Effect> effects;
    const DestinationCommit commit = [&](std::string_view checkpoint, const DestinationAction &action) {
      durable = checkpoint;
      effects.push_back(action.effect);
      return true;
    };
    const auto observe = [&](const RemovalEvidence &candidate) {
      return destinations.observe_removal(godot, candidate, Policy::protected_sync, commit);
    };
    auto partial = evidence;
    partial.explicit_local_remove = false;
    CHECK(observe(partial) == Result::rejected);
    partial = evidence;
    partial.inventory_complete = false;
    CHECK(observe(partial) == Result::rejected);
    partial = evidence;
    partial.scene_open = false;
    CHECK(observe(partial) == Result::rejected);
    CHECK(effects.empty());
    CHECK(observe(evidence) == Result::applied);
    const auto prompt = destinations.pending(godot, 43);
    CHECK(prompt.has_value());
    if (!prompt) return;

    auto wrong_destination = evidence;
    wrong_destination.key = unity;
    CHECK(destinations.resolve(*prompt, wrong_destination, Policy::protected_sync, Choice::unlink,
                               commit) == Result::rejected);
    CHECK(destinations.resolve(*prompt, evidence, Policy::protected_sync, Choice::delete_source,
                               commit) == Result::rejected);
    CHECK(destinations.resolve(*prompt, evidence, Policy::protected_sync, Choice::unlink,
                               [](auto, const auto &) { return false; }) == Result::commit_failed);
    CHECK(destinations.linked(godot));

    DestinationLedger reopened;
    CHECK(reopened.load(durable));
    CHECK(!reopened.load(durable + "unexpected data\n"));
    CHECK(reopened.save() == durable);
    CHECK(reopened.resolve(*prompt, evidence, Policy::protected_sync, Choice::unlink, commit) ==
          Result::applied);
    CHECK(effects.back() == Effect::unlink_destination);
    CHECK(reopened.load(durable));
    // Keep the unlink when an existing checkpoint cannot be read.
    CHECK(!reopened.load({}));
    CHECK(reopened.save() == durable);
    CHECK(!reopened.linked(godot));
    CHECK(reopened.linked(unity));
    CHECK(reopened.observe_removal(godot, evidence, Policy::protected_sync, commit) == Result::stale);

    evidence.key = unity;
    CHECK(reopened.observe_removal(unity, evidence, Policy::protected_sync, commit) == Result::applied);
    const auto restore = reopened.pending(unity, 43);
    CHECK(restore.has_value());
    if (!restore) return;
    CHECK(reopened.resolve(*restore, evidence, Policy::protected_sync, Choice::restore, commit) ==
          Result::applied);
    CHECK(effects.back() == Effect::restore_destination);
    CHECK(reopened.load(durable));
    CHECK(!reopened.pending(unity, 43));
  });
}
