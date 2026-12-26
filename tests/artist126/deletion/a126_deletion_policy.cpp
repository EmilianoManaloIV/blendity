// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/deletion/a126_deletion_policy.h"

using namespace bl::artist126::deletion;

void test_a126_deletion_policy()
{
  test("Two-way asks once per event and automatic restore ignores reconnect gaps", [] {
    const Key key{"project", "main", "room", "unreal1", "stairs"};
    const Authority authority{true, true, true};
    SourceLedger source;
    DestinationLedger destinations;
    std::vector<DestinationAction> decisions;
    const SourceCommit save_source = [](auto, const auto &) { return true; };
    const DestinationCommit commit = [&](auto, const DestinationAction &action) {
      decisions.push_back(action);
      return true;
    };
    CHECK(source.apply(key, 43, SourceOp::live, authority, {}, save_source) == Result::applied);
    CHECK(deletion_policy("") == Policy::protected_sync);
    CHECK(deletion_policy("unknown") == Policy::protected_sync);
    CHECK(!policy_prompt(Policy::automatic_restore));

    const auto two_way = deletion_policy("two_way");
    const auto labels = policy_prompt(two_way);
    CHECK(labels && labels->choices[0] == Choice::keep_source);
    RemovalEvidence evidence{key, 1, 43, true, false, true, true, true, true, true, true};
    CHECK(destinations.observe_removal(key, evidence, two_way, commit) == Result::rejected);
    evidence.connected = true;
    CHECK(destinations.observe_removal(key, evidence, two_way, commit) == Result::applied);
    const auto first = destinations.pending(key, 43);
    CHECK(first.has_value());
    if (!first) return;
    CHECK(destinations.resolve(*first, evidence, two_way, Choice::keep_source, commit) ==
          Result::applied);
    CHECK(decisions.back().effect == Effect::none);
    CHECK(source.allows_work(key, 43, true));

    evidence.local_event = 2;
    CHECK(destinations.observe_removal(key, evidence, two_way, commit) == Result::applied);
    const auto second = destinations.pending(key, 43);
    CHECK(second.has_value());
    if (!second) return;
    CHECK(destinations.resolve(*first, evidence, two_way, Choice::delete_source, commit) ==
          Result::rejected);
    CHECK(destinations.resolve(*second, evidence, Policy::protected_sync, Choice::delete_source,
                               commit) == Result::rejected);
    CHECK(destinations.resolve(*second, evidence, two_way, Choice::delete_source, commit) ==
          Result::applied);
    CHECK(accepts_reverse_removal(decisions.back(), source, true));
    CHECK(!accepts_reverse_removal(decisions.back(), source, false));
    CHECK(source.apply(key, 44, SourceOp::remove, authority, {}, save_source) == Result::applied);
    CHECK(!accepts_reverse_removal(decisions.back(), source, true));
    CHECK(destinations.resolve(*second, evidence, two_way, Choice::delete_source, commit) ==
          Result::stale);

    CHECK(source.apply(key, 45, SourceOp::restore, authority, {}, save_source) == Result::applied);
    auto after_undo = evidence;
    after_undo.source_revision = 45;
    const auto committed = decisions.size();
    CHECK(destinations.resolve(*second, after_undo, two_way, Choice::delete_source, commit) ==
          Result::rejected);
    CHECK(!accepts_reverse_removal(decisions.back(), source, true));
    CHECK(decisions.size() == committed);

    const auto automatic = deletion_policy("restore");
    evidence.source_revision = 45;
    evidence.local_event = 3;
    evidence.explicit_local_remove = false;
    CHECK(destinations.observe_removal(key, evidence, automatic, commit) == Result::rejected);
    evidence.explicit_local_remove = true;
    CHECK(destinations.observe_removal(key, evidence, automatic, commit) == Result::applied);
    CHECK(decisions.back().effect == Effect::restore_destination);
    CHECK(destinations.observe_removal(key, evidence, automatic, commit) == Result::stale);
  });
}
