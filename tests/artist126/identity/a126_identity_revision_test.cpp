// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/identity/a126_identity_revision.h"

#include <algorithm>
#include <array>

namespace {
using namespace bl::artist126::identity;

using Result = ApplyResult;

const Scope scope{"p1", "b1", "s1"};

Envelope message(uint64_t revision, Op op, const char *component = "mesh",
                 const char *asset = "mesh1")
{
  return {{scope, "o1", component, asset}, revision, op};
}

std::string replace_field(std::string json, const char *before, const char *after)
{
  json.replace(json.find(before), std::strlen(before), after);
  return json;
}

struct Receiver {
  RevisionStore store{scope};
  std::vector<std::string> journal;
  std::size_t committed_count = 0;
  bool healthy = true;

  Result receive(const Envelope &envelope, bool negotiated = true)
  {
    return store.apply(envelope, negotiated,
        [&](const Envelope &incoming, std::string_view record, std::size_t count) {
          CHECK(incoming.revision == envelope.revision);
          CHECK(count == committed_count + 1);
          CHECK(store.apply(envelope, true, {}) == Result::Busy);
          if (!healthy) return false;
          journal.emplace_back(record);
          committed_count = count;
          return true;
        });
  }
};

}  // namespace

void test_a126_identity_revision()
{
  test("Live Link revision envelopes use strict JSON and lossless uint64", [] {
    constexpr auto last = std::numeric_limits<uint64_t>::max();
    const auto wire = encode(message(last, Op::Preview));
    const auto decoded = decode(wire);
    CHECK(decoded && decoded->revision == last);
    CHECK(decoded && encode(*decoded) == wire);
    CHECK(next_revision(last - 1) == last);
    CHECK(!next_revision(last));
    CHECK(!decode(wire + "x"));
    CHECK(!decode(wire.substr(0, wire.size() - 1)));
    CHECK(!decode(wire.substr(0, wire.size() - 1) + ",}"));
    CHECK(!decode(wire.substr(0, wire.size() - 1) + R"(,"op":"final"})"));
    CHECK(!decode(wire.substr(0, wire.size() - 1) + R"(,"x":"extra"})"));
    CHECK(!decode(replace_field(wire, R"("18446744073709551615")", R"("18446744073709551616")")));
    CHECK(!decode(replace_field(wire, R"("18446744073709551615")", R"("0001")")));
    CHECK(!decode(replace_field(wire, R"("18446744073709551615")", "41")));
    CHECK(!decode(replace_field(wire, R"("o1")", R"("\o1")")));
    CHECK(!decode(replace_field(wire, R"("o1")", R"("\u006Z1")")));
    CHECK(decode(replace_field(wire, R"("o1")", R"("\u006f1")")).has_value());
    CHECK(encode(message(44, Op::Delete)).empty());
    CHECK(encode(message(0, Op::Final)).empty());
    CHECK(decode(encode(message(44, Op::Delete, "root", ""))).has_value());
  });

  test("Live Link rejects late and unseen updates through delete, reconnect and explicit restore", [] {
    Receiver receiver;
    const auto final = message(41, Op::Final);
    const auto preview = message(42, Op::Preview);
    CHECK(receiver.receive(final, false) == Result::NotNegotiated);
    auto other_branch = final;
    other_branch.target.scope.branch = "different";
    CHECK(receiver.receive(other_branch) == Result::WrongScope);
    CHECK(receiver.receive(final) == Result::Applied);
    CHECK(receiver.receive(preview) == Result::Applied);
    auto state = receiver.store.inspect(final.target);
    CHECK(state && state->final && state->final->revision == 41);
    CHECK(state && state->preview && state->preview->revision == 42);

    CHECK(receiver.receive(message(43, Op::Final)) == Result::Applied);
    CHECK(receiver.receive(preview) == Result::Stale);
    const auto deletion = message(44, Op::Delete, "root", "");
    CHECK(receiver.receive(deletion) == Result::Applied);
    CHECK(receiver.receive(deletion) == Result::Replay);
    CHECK(receiver.receive(message(45, Op::Final, "unseen")) == Result::Deleted);

    RevisionStore reopened(scope);
    auto truncated = receiver.journal;
    truncated.pop_back();
    CHECK(!reopened.load_journal(truncated, receiver.committed_count));
    CHECK(reopened.load_journal(receiver.journal, receiver.committed_count));
    CHECK(reopened.object_status("o1").deleted);
    CHECK(reopened.inspect(final.target) == nullptr);

    const auto commit = [](const Envelope &, std::string_view, std::size_t) { return true; };
    CHECK(reopened.apply(message(45, Op::Final, "unseen"), true, commit) == Result::Deleted);
    CHECK(reopened.apply(message(45, Op::Restore, "root", ""), true, commit) == Result::Applied);
    CHECK(reopened.apply(message(43, Op::Final, "unseen"), true, commit) == Result::Stale);
    CHECK(reopened.apply(message(46, Op::Final, "unseen"), true, commit) == Result::Applied);
    CHECK(reopened.object_status("o1").high_water == 46);
    CHECK(!reopened.object_status("o1").deleted);
  });

  test("Live Link cancels and finishes previews idempotently and applies native changes atomically", [] {
    Receiver receiver;
    const auto final = message(41, Op::Final);
    const auto preview = message(44, Op::Preview);
    CHECK(receiver.receive(final) == Result::Applied);
    CHECK(receiver.receive(preview) == Result::Applied);
    CHECK(receiver.receive(preview) == Result::Replay);
    CHECK(receiver.receive(message(42, Op::Final, "collider", "collider1")) == Result::Applied);
    CHECK(receiver.receive(message(44, Op::Final, "collider", "collider1")) == Result::Conflict);

    RevisionStore reopened(scope);
    CHECK(reopened.load_journal(receiver.journal, receiver.committed_count));
    const auto *state = reopened.inspect(final.target);
    CHECK(state && state->latest == 44 && !state->preview && state->final &&
          state->final->revision == 41);

    auto cancel = message(44, Op::Cancel);
    receiver.healthy = false;
    CHECK(receiver.receive(cancel) == Result::NativeFailed);
    CHECK(receiver.committed_count == 3);
    state = receiver.store.inspect(final.target);
    CHECK(state && state->preview && state->preview->revision == 44);
    receiver.healthy = true;
    CHECK(receiver.receive(cancel) == Result::Applied);
    CHECK(receiver.receive(cancel) == Result::Replay);
    state = receiver.store.inspect(final.target);
    CHECK(state && !state->preview && state->final && state->final->revision == 41);
    CHECK(receiver.receive(message(44, Op::Final)) == Result::Conflict);
    CHECK(receiver.receive(message(45, Op::Cancel)) == Result::Applied);
    CHECK(receiver.receive(message(45, Op::Preview)) == Result::Stale);
    CHECK(receiver.receive(message(46, Op::Preview)) == Result::Applied);
    CHECK(receiver.receive(message(46, Op::Final)) == Result::Applied);
    CHECK(receiver.receive(message(46, Op::Final, "mesh", "changed")) == Result::Conflict);

    const auto ack = make_ack(message(46, Op::Final));
    CHECK(ack.has_value());
    if (!ack) return;
    const auto decoded = decode(encode(*ack));
    CHECK(decoded && decoded->op == Op::Ack && decoded->ack_op == Op::Final);
    CHECK(!make_ack(*ack));
    CHECK(receiver.receive(*ack) == Result::Acknowledgement);
    CHECK(receiver.committed_count == 7);
  });

  test("Live Link replays every ordering of edits and acknowledgements without reviving a deleted placement", [] {
    const auto deletion = message(44, Op::Delete, "root", "");
    const auto ack = make_ack(deletion);
    CHECK(ack.has_value());
    if (!ack) return;
    const std::array<Envelope, 6> frames{
        message(41, Op::Final), message(42, Op::Preview), message(42, Op::Cancel),
        message(43, Op::Final, "unseen"), deletion, *ack};
    std::array<std::size_t, frames.size()> order{0, 1, 2, 3, 4, 5};
    do {
      Receiver receiver;
      bool deleted = false;
      for (std::size_t index : order) {
        const auto &frame = frames[index];
        const auto count_before = receiver.committed_count;
        const auto applied = receiver.receive(frame);
        if (frame.op == Op::Delete) {
          CHECK(applied == Result::Applied);
          deleted = true;
        }
        else if (frame.op == Op::Ack) {
          CHECK(applied == Result::Acknowledgement);
          CHECK(receiver.committed_count == count_before);
        }
        else if (deleted) {
          CHECK(applied == Result::Stale);
          CHECK(receiver.committed_count == count_before);
        }
        CHECK(receiver.store.object_status("o1").deleted == deleted);
      }
      RevisionStore reopened(scope);
      CHECK(reopened.load_journal(receiver.journal, receiver.committed_count));
      CHECK(reopened.object_status("o1").deleted);
      CHECK(reopened.object_status("o1").barrier == deletion.revision);
      CHECK(reopened.inspect(frames.front().target) == nullptr);
      CHECK(reopened.inspect(frames[3].target) == nullptr);
      CHECK(reopened.apply(message(45, Op::Final, "unseen"), true, {}) == Result::Deleted);
    } while (std::next_permutation(order.begin(), order.end()));
  });

  test("Live Link rejects damaged journals atomically and retries a failed native deletion", [] {
    Receiver receiver;
    const auto final = message(41, Op::Final);
    const auto deletion = message(44, Op::Delete, "root", "");
    CHECK(receiver.receive(final) == Result::Applied);
    receiver.healthy = false;
    CHECK(receiver.receive(deletion) == Result::NativeFailed);
    CHECK(receiver.committed_count == 1);
    CHECK(receiver.store.object_status("o1").high_water == final.revision);
    CHECK(!receiver.store.object_status("o1").deleted);
    const auto *state = receiver.store.inspect(final.target);
    CHECK(state && state->final && state->final->revision == final.revision);

    receiver.healthy = true;
    CHECK(receiver.receive(deletion) == Result::Applied);
    auto foreign = deletion;
    foreign.target.scope.scene = "elsewhere";
    const auto ack = make_ack(deletion);
    CHECK(ack.has_value());
    if (!ack) return;

    RevisionStore reopened(scope);
    for (const auto &bad : {std::string("{"), encode(foreign), encode(*ack), encode(final)}) {
      auto damaged = receiver.journal;
      damaged.back() = bad;
      CHECK(!reopened.load_journal(damaged, receiver.committed_count));
      CHECK(reopened.object_status("o1").high_water == 0);
      CHECK(reopened.inspect(final.target) == nullptr);
    }
    CHECK(reopened.load_journal(receiver.journal, receiver.committed_count));
    CHECK(reopened.object_status("o1").deleted);
    CHECK(!reopened.load_journal(receiver.journal, receiver.committed_count));
  });
}
