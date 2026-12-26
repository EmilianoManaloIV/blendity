// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/deletion/a126_deletion_clip.h"
#include "../../../src/editor/artist126/deletion/a126_deletion_source.h"

using namespace bl::artist126::deletion;

void test_a126_deletion_source()
{
  test("Source deletion cancels pending clips that animate the deleted object", [] {
    struct Target {
      uint64_t id;
    };
    struct Job {
      uint64_t root;
      std::vector<Target> targets;
    };
    const Job parent_animation{7, {{9}, {11}}};
    const Job unrelated_animation{13, {{15}}};
    CHECK(clip_references(parent_animation, 7));
    CHECK(clip_references(parent_animation, 9));
    CHECK(!clip_references(unrelated_animation, 9));
  });
  test("Live Link retires a staircase and rejects late jobs after restart", [] {
    const Key stairs{"project", "main", "room", "unity1", "stairs"};
    const Key door{"project", "main", "room", "unity1", "door"};
    const Authority committed{true, true, true};
    const std::vector<Part> inventory{
      {"root", PartKind::object, stairs, "", "stairs-mesh"},
      {"lod", PartKind::lod, stairs, "root", "stairs-mesh"},
      {"helper", PartKind::helper, stairs, "root", ""},
      {"collider", PartKind::collider, stairs, "root", ""},
      {"volume", PartKind::volume, stairs, "root", ""},
      {"job", PartKind::queued_work, stairs, "", ""},
      {"user-child", PartKind::object, {}, "root", ""},
      {"door", PartKind::object, door, "", "door-mesh"},
    };
    SourceLedger source;
    std::string durable;
    Retirement retired;
    const SourceCommit commit = [&](std::string_view checkpoint, const Retirement &effects) {
      durable = checkpoint;
      retired = effects;
      return true;
    };
    CHECK(source.apply(stairs, 43, SourceOp::live, committed, inventory, commit) == Result::applied);
    CHECK(source.allows_work(stairs, 43, true));
    CHECK(!source.allows_work(stairs, 43, false));
    CHECK(source.apply(stairs, 44, SourceOp::remove, {true, false, true}, inventory, commit) ==
          Result::rejected);
    CHECK(source.apply(stairs, 44, SourceOp::remove, {false, true, true}, inventory, commit) ==
          Result::rejected);
    CHECK(source.apply(stairs, 44, SourceOp::remove, {true, true, false}, inventory, commit) ==
          Result::rejected);

    auto ambiguous = inventory;
    ambiguous.push_back({"root", PartKind::object, door, "", ""});
    CHECK(source.apply(stairs, 44, SourceOp::remove, committed, ambiguous, commit) ==
          Result::rejected);
    CHECK(source.apply(stairs, 44, SourceOp::remove, committed, inventory,
                       [](auto, const auto &) { return false; }) == Result::commit_failed);
    CHECK(retired.parts.empty());
    CHECK(source.allows_work(stairs, 43, true));

    CHECK(source.apply(stairs, 44, SourceOp::remove, committed, inventory, commit) ==
          Result::applied);
    CHECK(retired.parts.size() == 6);
    CHECK(retired.preserve_children == std::vector<std::string>{"user-child"});
    CHECK(retired.assets == std::vector<std::string>{"stairs-mesh"});

    SourceLedger reopened;
    CHECK(reopened.load(durable));
    CHECK(!reopened.load(durable.substr(0, durable.size() - 4)));
    // Treat a zero-byte checkpoint as damaged to keep the tombstone blocking late updates.
    CHECK(!reopened.load({}));
    CHECK(reopened.save() == durable);
    CHECK(reopened.apply(stairs, 43, SourceOp::live, committed, inventory, commit) == Result::stale);
    CHECK(!reopened.allows_work(stairs, 42, true));
    CHECK(reopened.apply(stairs, 44, SourceOp::remove, committed, inventory, commit) == Result::stale);
    CHECK(reopened.apply(stairs, 45, SourceOp::live, committed, inventory, commit) ==
          Result::rejected);
    CHECK(reopened.apply(stairs, 45, SourceOp::restore, committed, ambiguous, commit) ==
          Result::rejected);
    CHECK(!reopened.allows_work(stairs, 45, true));
    CHECK(reopened.apply(stairs, 45, SourceOp::restore, committed, inventory, commit) ==
          Result::applied);
    CHECK(reopened.allows_work(stairs, 45, true));
    CHECK(!reopened.allows_work(stairs, 43, true));
  });

  test("A rejected retirement commit leaves prior revisions and blocks reentrant removal", [] {
    const Key stairs{"project", "main", "room", "unity1", "stairs"};
    const Key door{"project", "main", "room", "unity1", "door"};
    const Authority committed{true, true, true};
    const SourceCommit save = [](auto, const auto &) { return true; };
    SourceLedger source;
    CHECK(source.apply(stairs, 43, SourceOp::live, committed, {}, save) == Result::applied);
    CHECK(source.apply(door, 19, SourceOp::live, committed, {}, save) == Result::applied);

    const auto before = source.save();
    const SourceCommit failed_commit = [&](std::string_view checkpoint, const Retirement &) {
      CHECK(checkpoint != before);
      CHECK(!source.load(checkpoint));
      CHECK(source.apply(door, 20, SourceOp::remove, committed, {}, save) == Result::rejected);
      return false;
    };
    CHECK(source.apply(stairs, 44, SourceOp::remove, committed, {}, failed_commit) ==
          Result::commit_failed);
    CHECK(source.save() == before);
    CHECK(source.allows_work(stairs, 43, true));
    CHECK(source.allows_work(door, 19, true));
    CHECK(source.apply(stairs, 44, SourceOp::remove, committed, {}, save) == Result::applied);
    CHECK(!source.allows_work(stairs, 43, true));
    CHECK(source.allows_work(door, 19, true));
  });
}
