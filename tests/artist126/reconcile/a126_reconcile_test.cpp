// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/recoverywire/a126_recoverywire_remote.h"
#include "../../../src/editor/artist126/revisionwire/a126_revisionwire_provider.h"

#include <random>

namespace {
void native_receipts_require_current_inventory() {
  artist126::syncsender::Peer peer;
  peer.scope = {"p", "b", "s"};
  peer.binding = {"unity-a", "s", "abc"};
  const auto inventory = peer.inventory("two_way", 123, {17, 18}, 29);
  CHECK(inventory.find(R"("catalog126":1,"retention_days":29)") != std::string::npos);
  CHECK(inventory.find(R"("revision":"123","objects":["17","18"])") != std::string::npos);
  CHECK(peer.inventory("protect", 123, {}, -1).empty());
  CHECK(peer.inventory("protect", 0, {17}).empty());

  artist126::recoverywire::Remote remote;
  remote.begin(5, peer, 123, {17, 18});
  const std::string base = R"({"t":"catalog126","v":1,"project":"p","branch":"b","scene":"s",)"
                           R"("peer":"unity-a","session":"abc","destination":"native","revision":"123",)";
  const auto ready = base + R"("action":"ready"})";
  const auto reverse = base + R"("action":"reverse","owner":"17","event":"1"})";
  CHECK(!remote.receive(reverse, peer, true));
  auto changed = [](std::string row, const std::string &from, const std::string &to) {
    return row.replace(row.find(from), from.size(), to);
  };
  for (const auto &invalid : {ready + "!", ready + std::string(2048, ' '),
                              changed(ready, "native", "../local"), changed(ready, "123", "122"),
                              changed(ready, "abc", "old"), changed(ready, "unity-a", "other"),
                              changed(ready, "\"b\"", "\"main\""), changed(ready, "\"p\"", "\"\""),
                              changed(ready, "\"s\"", "\"scene2\""), changed(ready, ":1,", ":2,"),
                              changed(ready, ":1,", ":1,\"v\":1,")}) {
    CHECK(!remote.receive(invalid, peer, true));
    CHECK(!remote.manifest.inventory.complete);
  }
  CHECK(remote.receive(ready, peer, true));
  CHECK(!remote.receive(changed(ready, "native", "second"), peer, true));
  CHECK(!remote.receive(reverse, peer, false));
  CHECK(!remote.receive(changed(reverse, "17", "19"), peer, true));
  CHECK(!remote.receive(changed(reverse, "17", "017"), peer, true));
  CHECK(!remote.receive(changed(reverse, "17", "18446744073709551616"), peer, true));
  CHECK(!remote.receive(changed(reverse, "\"1\"", "\"0\""), peer, true));
  CHECK(!remote.reverse_allowed(true));
  CHECK(!remote.receive(reverse, peer, true, true));
  CHECK(remote.receive(reverse, peer, true));
  CHECK(remote.reverse_allowed(true) && !remote.reverse_allowed(false));
  CHECK(!remote.receive(changed(reverse, "17", "18"), peer, true));
  const auto cancel = changed(reverse, "reverse", "cancel");
  CHECK(!remote.receive(changed(cancel, "17", "18"), peer, true));
  CHECK(remote.owner == 17 && remote.receive(cancel, peer, true, true));
  CHECK(!remote.reverse_allowed(true) && !remote.receive(reverse, peer, true));
  const auto restore = changed(changed(reverse, "reverse", "restore"), "\"1\"", "\"2\"");
  CHECK(remote.receive(restore, peer, false));
  CHECK(remote.restore && !remote.reverse_allowed(true));
  peer.inventory_due = false;
  CHECK(remote.pending_restore(peer, false));
  CHECK(!remote.pending_restore(peer, true));
  peer.inventory_due = true;
  CHECK(!remote.pending_restore(peer, false));
  peer.inventory_due = false;
  auto rebound = peer;
  rebound.binding.session = "new";
  CHECK(!remote.pending_restore(rebound, false));
  CHECK(remote.receive(changed(restore, "restore", "cancel"), peer, true, true));
  CHECK(!remote.pending_restore(peer, false));
  remote.begin(5, peer, 124, {17});
  CHECK(!remote.owner && !remote.restore && !remote.receive(ready, peer, true));
  CHECK(remote.receive(changed(ready, "123", "124"), peer, true));
  CHECK(!remote.receive(changed(reverse, "123", "124"), peer, true));
}

void explicit_root_history_survives_reopen() {
  namespace fs = std::filesystem;
  namespace rw = artist126::revisionwire;
  const auto dir = fs::temp_directory_path() / ("blendity-reconcile-" + std::to_string(std::random_device{}()));
  const bool created = fs::create_directory(dir);
  CHECK(created);
  if (!created) return;
  const auto project = dir / "project";
  const auto head = project / ".git/HEAD";
  const auto marker = project / "room.ll125/identity";
  fs::create_directories(head.parent_path());
  fs::create_directories(marker.parent_path());
  rw::Context context{(dir / "state").u8string(), project.u8string(), (project / "room").u8string(),
                      std::string(32, 'a'), 1};
  std::ofstream(project / "room") << "scene";
  std::ofstream(marker) << context.scene;
  std::ofstream(head) << "ref: refs/heads/main\n";
  rw::Provider initial, reopened;
  CHECK(!initial.record({17}, false));
  CHECK(initial.open(context));
  auto history = [&] { return initial.history_scope(context.root, context.file, context.scene, 1); };
  const auto original = history();
  CHECK(!original.empty());
  CHECK(initial.history_scope(context.root, context.file + "copy", context.scene, 1).empty());
  CHECK(initial.history_scope(context.root, context.file, context.scene, 2).empty());
  CHECK(!initial.record({17}, true));
  CHECK(!initial.record({17, 0}, false) && initial.roots().empty());
  CHECK(initial.record({17, 18}, false));
  const auto removed = initial.roots();
  CHECK(removed.size() == 2 && !removed.at(17).restore && removed.at(18).revision > removed.at(17).revision);
  CHECK(reopened.open(context));
  CHECK(!initial.record({17}, true));
  CHECK(!reopened.record({17, 19}, true));
  CHECK(reopened.roots().count(17) && !reopened.roots().at(17).restore);
  CHECK(reopened.record({17}, true));
  CHECK(!reopened.record({17}, true));
  std::ofstream(head) << "ref: refs/heads/edit\n";
  CHECK(!reopened.record({18}, true));
  CHECK(initial.open(context) && initial.roots().empty());
  CHECK(history() != original);
  std::ofstream(head) << "ref: refs/heads/main\n";
  CHECK(initial.open(context));
  CHECK(history() == original);
  const auto replay = initial.roots();
  CHECK(replay.size() == 2 && replay.at(17).restore && replay.at(17).revision > removed.at(18).revision &&
        !replay.at(18).restore && replay.at(18).revision == removed.at(18).revision);
  CHECK(initial.record({17}, false));
  CHECK(reopened.open(context) && reopened.roots().count(17) && !reopened.roots().at(17).restore);
  std::ofstream(marker) << std::string(32, 'b');
  CHECK(!reopened.record({17}, true));
  fs::remove_all(dir);
}
}  // namespace

void test_a126_reconcile() {
  native_receipts_require_current_inventory();
  explicit_root_history_survives_reopen();
}
