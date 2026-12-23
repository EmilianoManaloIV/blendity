// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/editor/ll125/ll125_incoming.h"

namespace {
using namespace bl::ll125;

struct IncomingFixture {
  const std::string wall = "v1/house/room/i1/wall";
  const std::string old_pose = "[0,0,0,0,0,0,1,1,1,1]";
  const std::string new_pose = "[1,0,0,0,0,0,1,1,1,1]";
  EditContext c{true, "house", "unity1", 7, 0, {}};
  EditProposal p{1, "house", "unity1", 9, {{wall, "transform", 7, new_pose}, {wall, "mesh", 7, "B"}}};
  IncomingChanges inbox;
  IncomingAdapter adapter;
  bool current_topology = true, writable = true;
  std::vector<EditAck> receipts;
  std::vector<std::vector<EditWrite>> transactions;

  EditField &pose() { return c.fields[{wall, "transform"}]; }
  EditField &mesh() { return c.fields[{wall, "mesh"}]; }

  IncomingFixture() {
    pose() = {7, old_pose, EditAuthority::Trusted, false};
    mesh() = {7, "A", EditAuthority::Trusted, false};
    adapter.can_edit = true;
    adapter.validate = [this](const EditChange &change) {
      return change.target == wall && (change.field != "mesh" || current_topology);
    };
    adapter.commit = [this](const EditAck &ack, const std::vector<EditWrite> &writes) {
      if (!writable) return false;
      receipts.push_back(ack);
      transactions.push_back(writes);
      return true;
    };
  }
};
} // namespace

void run_ll125_1082_tests() {
  using namespace bl::ll125;
  test("Incoming mesh and transform require one approval and one Undo", [] {
    IncomingFixture f;
    CHECK(f.inbox.stage(f.c, f.p, f.adapter).status == EditStatus::Review);
    CHECK(f.transactions.empty());
    CHECK(f.inbox.approve(f.c, f.adapter).status == EditStatus::Applied);
    CHECK(f.transactions.size() == 1 && f.transactions.front().size() == 2);
    CHECK(!f.receipts.empty() && edit_ack_matches(f.p, f.receipts.front()));
    CHECK(!edit_should_forward(f.p, "unity1") && edit_should_forward(f.p, "unreal1"));
    CHECK(f.pose().value == f.new_pose && f.mesh().value == "B" && f.c.revision == 8);
    CHECK(f.inbox.undo(f.c, f.adapter).status == EditStatus::Applied);
    CHECK(f.transactions.size() == 2 && f.transactions.back().size() == 2);
    CHECK(!f.receipts.empty() && f.receipts.back().sequence == 0 && f.c.last_sequence == 9);
    CHECK(f.pose().value == f.old_pose && f.mesh().value == "A");
    CHECK(f.pose().revision == 9 && f.mesh().revision == 9);
    CHECK(f.inbox.redo(f.c, f.adapter).status == EditStatus::Applied);
    CHECK(f.pose().value == f.new_pose && f.mesh().value == "B" && f.c.revision == 10);
    f.pose().value = f.old_pose;
    f.pose().revision = ++f.c.revision;
    CHECK(f.inbox.undo(f.c, f.adapter).status == EditStatus::Conflict);
    CHECK(f.mesh().value == "B" && f.transactions.size() == 3);
  });
  test("Approval rechecks obsolete topology, local changes and write permission", [] {
    IncomingFixture f;
    f.adapter.can_edit = false;
    CHECK(f.inbox.stage(f.c, f.p, f.adapter).status == EditStatus::Forbidden);
    f.adapter.can_edit = true;
    CHECK(f.inbox.stage(f.c, f.p, f.adapter).status == EditStatus::Review);
    f.current_topology = false;
    CHECK(f.inbox.approve(f.c, f.adapter).status == EditStatus::Forbidden);
    f.current_topology = true;
    f.mesh().local_override = true;
    CHECK(f.inbox.approve(f.c, f.adapter).status == EditStatus::Forbidden);
    f.mesh().local_override = false;
    f.mesh().value = "local";
    f.mesh().revision = ++f.c.revision;
    CHECK(f.inbox.approve(f.c, f.adapter).status == EditStatus::Conflict);
    CHECK(f.transactions.empty() && f.c.last_sequence == 0);
    CHECK(f.pose().value == f.old_pose && f.mesh().value == "local");
  });
  test("Failed receipt leaves exact reviewed rows available for retry and recovery", [] {
    IncomingFixture f;
    CHECK(f.inbox.stage(f.c, f.p, f.adapter).status == EditStatus::Review);
    f.p.changes.front().value = f.old_pose;
    CHECK(f.inbox.approve(f.c, f.adapter, {0, 0}).status == EditStatus::Invalid);
    f.writable = false;
    CHECK(f.inbox.approve(f.c, f.adapter, {0}).status == EditStatus::Invalid);
    CHECK(f.inbox.pending() && f.c.last_sequence == 0 && f.c.revision == 7);
    CHECK(f.pose().value == f.old_pose && f.transactions.empty());
    f.writable = true;
    CHECK(f.inbox.approve(f.c, f.adapter, {0}).status == EditStatus::Applied);
    CHECK(f.pose().value == f.new_pose && f.mesh().value == "A" && !f.inbox.pending());
    IncomingChanges recovered;
    auto restored = f.c;
    restored.last_sequence = f.receipts.empty() ? 0 : f.receipts.front().sequence;
    CHECK(recovered.stage(restored, f.p, f.adapter).status == EditStatus::Replay);
    CHECK(f.transactions.size() == 1);
  });
  test("Reject consumes a receipt and trusted transforms still require valid rotation", [] {
    IncomingFixture f;
    CHECK(f.inbox.stage(f.c, f.p, f.adapter).status == EditStatus::Review);
    CHECK(f.inbox.reject(f.c, f.adapter).status == EditStatus::Rejected);
    CHECK(f.transactions.size() == 1 && f.transactions.front().empty());
    CHECK(f.inbox.stage(f.c, f.p, f.adapter).status == EditStatus::Replay);
    ++f.p.sequence;
    f.p.changes.resize(1);
    f.p.changes.front().value = "[1,0,0,0,0,0,0,1,1,1]";
    CHECK(f.inbox.stage(f.c, f.p, f.adapter).status == EditStatus::Invalid);
    CHECK(f.c.revision == 7 && f.pose().value == f.old_pose);
    f.p.changes.front().value = f.new_pose;
    CHECK(f.inbox.stage(f.c, f.p, f.adapter).status == EditStatus::Applied);
    CHECK(f.pose().value == f.new_pose && f.c.last_sequence == 10);
  });
  test("Undo remains local after the final peer sequence and needs a restorable baseline", [] {
    IncomingFixture f;
    f.p.changes.resize(1);
    f.p.sequence = ~std::uint64_t{0};
    f.pose().value.clear();
    CHECK(f.inbox.stage(f.c, f.p, f.adapter).status == EditStatus::Invalid);
    f.pose().value = "bad";
    CHECK(f.inbox.stage(f.c, f.p, f.adapter).status == EditStatus::Invalid);
    CHECK(f.transactions.empty());
    f.pose().value = f.old_pose;
    CHECK(f.inbox.stage(f.c, f.p, f.adapter).status == EditStatus::Applied);
    CHECK(f.inbox.undo(f.c, f.adapter).status == EditStatus::Applied);
    CHECK(f.pose().value == f.old_pose && f.c.last_sequence == f.p.sequence);
    CHECK(f.inbox.redo(f.c, f.adapter).status == EditStatus::Applied);
    CHECK(f.pose().value == f.new_pose && f.c.last_sequence == f.p.sequence);
  });
}
