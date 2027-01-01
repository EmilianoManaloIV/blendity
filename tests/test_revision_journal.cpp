// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/revision_journal.h"

void test_revision_journal() {
  using Result = bl::RevisionResult;

  test("Repeated and late deliveries leave the newer confirmed mesh and recovery copy intact", [] {
    RevisionJournal journal("wall");
    const ChangeRecord first{"wall", 4, "original"}, newer{"wall", 7, "edited"};
    int writes = 0;
    std::string active;
    auto save = [&](const RecoveryRecord &next) {
      ++writes;
      active = next.confirmed.content_id;
      return true;
    };
    CHECK(journal.apply(first, save) == Result::Applied);
    CHECK(journal.record() && !journal.record()->previous);
    CHECK(journal.apply(newer, save) == Result::Applied);
    CHECK(journal.apply(newer, save) == Result::Replay);
    CHECK(journal.apply(newer, save) == Result::Replay);
    CHECK(journal.apply({"wall", 7, "different"}, save) == Result::Conflict);
    CHECK(journal.apply(first, save) == Result::Stale);
    CHECK(journal.apply({"wall", 6, "late"}, save) == Result::Stale);
    CHECK(writes == 2 && active == "edited");
    const auto &state = journal.record();
    CHECK(state && state->confirmed.revision == 7 && state->confirmed.content_id == "edited");
    CHECK(state && state->previous && state->previous->revision == 4 &&
          state->previous->content_id == "original");
  });

  test("Missing and unrelated changes never reach the destination", [] {
    RevisionJournal journal("wall");
    int writes = 0;
    auto save = [&](const RecoveryRecord &) { ++writes; return true; };
    CHECK(journal.apply({"other", 8, "mesh"}, save) == Result::Invalid);
    CHECK(journal.apply({"wall", 0, "mesh"}, save) == Result::Invalid);
    CHECK(journal.apply({"wall", 8, ""}, save) == Result::Invalid);
    CHECK(journal.apply({"wall", 8, "mesh"}, {}) == Result::Invalid);
    CHECK(RevisionJournal("").apply({"", 8, "mesh"}, save) == Result::Invalid);
    CHECK(!journal.record() && writes == 0);
  });

  test("Failed updates preserve both versions and allow a clean retry", [] {
    RevisionJournal journal("room");
    const ChangeRecord old{"room", 1, "a"}, current{"room", 2, "b"}, edit{"room", 3, "c"};
    CHECK(journal.load({current, old}));
    auto save = [](const RecoveryRecord &) { return true; };
    auto rollback = [&](const RecoveryRecord &next) {
      CHECK(next.previous && next.previous->content_id == "b");
      CHECK(journal.apply({"room", 4, "nested"}, save) == Result::Busy);
      return false;
    };
    CHECK(journal.apply(edit, rollback) == Result::Failed);
    const auto &state = journal.record();
    CHECK(state && state->confirmed.content_id == "b" && state->previous &&
          state->previous->content_id == "a");
    CHECK(journal.apply(edit, save) == Result::Applied);
    CHECK(state && state->confirmed.content_id == "c" && state->previous &&
          state->previous->content_id == "b");
  });

  test("Reconnecting cannot rewind a confirmed result even at the last revision", [] {
    RevisionJournal journal("room");
    const ChangeRecord old{"room", 1, "a"}, last{"room", UINT64_MAX, "b"};
    CHECK(!journal.load({old, last}));
    CHECK(!journal.load({last, last}));
    CHECK(!journal.load({last, ChangeRecord{"other", 1, "a"}}));
    CHECK(!journal.load({ChangeRecord{"room", 0, "b"}, old}));
    CHECK(!journal.record());
    CHECK(journal.load({last, old}));
    CHECK(!journal.load({old, std::nullopt}));
    CHECK(journal.apply(old, {}) == Result::Stale);
    CHECK(journal.apply(last, {}) == Result::Replay);
    CHECK(journal.record() && journal.record()->confirmed.revision == UINT64_MAX);
  });

  test("Failed first delivery cannot install a nested checkpoint or consume the last revision", [] {
    RevisionJournal journal("room");
    const ChangeRecord old{"room", 3, "saved"}, last{"room", UINT64_MAX, "final"};
    int writes = 0;
    auto save = [&](const RecoveryRecord &) { ++writes; return true; };
    auto fail = [&](const RecoveryRecord &next) {
      ++writes;
      CHECK(!next.previous && !journal.record());
      CHECK(!journal.load({old, std::nullopt}));
      CHECK(journal.apply(old, save) == Result::Busy);
      return false;
    };
    CHECK(journal.apply(last, fail) == Result::Failed);
    CHECK(!journal.record() && writes == 1);
    CHECK(!journal.load({last, ChangeRecord{"room", 3, ""}}));
    CHECK(journal.load({old, std::nullopt}));
    CHECK(journal.apply(last, save) == Result::Applied);
    CHECK(journal.apply({"room", 0, "wrapped"}, save) == Result::Invalid);
    CHECK(journal.apply(last, save) == Result::Replay);
    CHECK(journal.apply({"room", UINT64_MAX, "changed"}, save) == Result::Conflict);
    const auto &state = journal.record();
    CHECK(writes == 2 && state && state->confirmed.stream == "room" &&
          state->confirmed.revision == UINT64_MAX && state->confirmed.content_id == "final");
    CHECK(state && state->previous && state->previous->stream == "room" &&
          state->previous->revision == 3 && state->previous->content_id == "saved");
  });
}
