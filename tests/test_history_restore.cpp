// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/history_restore.h"

namespace {

struct StagedMesh final : PreparedRestore {
  std::string &live;
  std::string staged;

  StagedMesh(std::string &target, const std::string &bytes) : live(target), staged(bytes) {}
  void commit() noexcept override { live.swap(staged); }
};

struct RestoreFixture {
  std::string root = std::filesystem::absolute(std::filesystem::u8path(test_dir()) /
                     ("restore-" + std::to_string(test_run_stamp()))).u8string();
  LinkHistory history{root};
  RevisionJournal journal{"wall"};
  HistoryRestore restore{journal};
  std::string mesh = std::string("a\0b", 3) + std::string(17000, 'x');
  std::string engine = "engine before", source = "source before";
  LinkHistoryEntry entry;
  int preparations = 0;
  bool reject_source = false;

  bool init() {
    std::vector<LinkHistoryEntry> rows;
    if (!history.store({"wall", 1, "earlier"}, mesh) || !history.list(rows) ||
        rows.size() != 1) return false;
    entry = rows.front();
    return journal.load({{"wall", 4, "active"}, std::nullopt});
  }

  RevisionResult run(RestoreChoice choice, std::uint64_t revision = 5) {
    return restore.apply(history, entry, revision, choice, 9,
        [&](RestoreSide side, const std::string &bytes, const RecoveryRecord &next)
            -> std::unique_ptr<PreparedRestore> {
          ++preparations;
          CHECK(next.confirmed.revision == revision);
          CHECK(bytes == mesh);
          if (side == RestoreSide::Source && reject_source) return nullptr;
          return std::make_unique<StagedMesh>(side == RestoreSide::Engine ? engine : source, bytes);
        });
  }
};

}  // namespace

void test_history_restore() {
  test("Review pauses all sync until resume or a successful restore in both applications", [] {
    RestoreFixture f;
    CHECK(f.init());
    CHECK(f.run(RestoreChoice::Review) == RevisionResult::Applied);
    CHECK(f.engine == f.mesh && f.source == "source before" && f.preparations == 1);
    CHECK(!f.restore.allows_sync() && !f.restore.allows_geometry(10));
    f.restore.resume();
    CHECK(f.restore.allows_sync() && f.restore.allows_geometry(9));
    CHECK(f.run(RestoreChoice::Review) == RevisionResult::Replay);
    CHECK(f.restore.allows_sync() && f.preparations == 1);
    CHECK(f.run(RestoreChoice::Both) == RevisionResult::Conflict);
    CHECK(f.run(RestoreChoice::Review, 6) == RevisionResult::Applied);
    CHECK(f.run(RestoreChoice::Both, 7) == RevisionResult::Applied);
    CHECK(f.restore.allows_sync() && f.restore.allows_geometry(9));
    CHECK(f.engine == f.mesh && f.source == f.mesh);
  });

  test("An unavailable source leaves both meshes and the prior sync policy intact", [] {
    RestoreFixture f;
    CHECK(f.init());
    CHECK(f.run(RestoreChoice::EngineOnly) == RevisionResult::Applied);
    CHECK(f.restore.allows_sync() && f.engine == f.mesh && f.source == "source before");
    f.restore.resume();
    CHECK(!f.restore.allows_geometry(8) && !f.restore.allows_geometry(9));
    CHECK(f.restore.allows_geometry(10));
    f.engine = "new engine geometry";
    f.reject_source = true;
    CHECK(f.run(RestoreChoice::Both, 6) == RevisionResult::Failed);
    CHECK(f.preparations == 3 && f.engine == "new engine geometry" && f.source == "source before");
    CHECK(f.journal.record() && f.journal.record()->confirmed.revision == 5);
    CHECK(!f.restore.allows_geometry(9));
    f.reject_source = false;
    CHECK(f.run(RestoreChoice::Both, 6) == RevisionResult::Applied);
    CHECK(f.engine == f.mesh && f.source == f.mesh && f.restore.allows_geometry(9));
  });

  test("Downloads preserve binary mesh bytes and never replace another file", [] {
    RestoreFixture f;
    CHECK(f.init());
    const auto target = f.root + ".mesh";
    CHECK(!history_download(f.history, f.entry, "relative.mesh"));
    CHECK(history_download(f.history, f.entry, target));
    std::string actual;
    CHECK(fs::read_file(target, actual) && actual == f.mesh && LinkHistory::verify(f.entry, actual));
    CHECK(fs::write_file(target, "artist file"));
    CHECK(!history_download(f.history, f.entry, target));
    CHECK(fs::read_file(target, actual) && actual == "artist file");
  });

  test("Stale, wrong-stream and damaged snapshots cannot reach a live mesh or download", [] {
    RestoreFixture f;
    CHECK(f.init());
    CHECK(f.run(RestoreChoice::Both, 3) == RevisionResult::Stale);
    f.entry.change.stream = "roof";
    CHECK(f.run(RestoreChoice::Both) == RevisionResult::Invalid);
    f.entry.change.stream = "wall";
    const auto target = f.root + ".mesh";
    ++f.entry.bytes;
    CHECK(!history_download(f.history, f.entry, target));
    CHECK(f.run(RestoreChoice::Both) == RevisionResult::Failed);
    --f.entry.bytes;
    CHECK(fs::write_file(fs::join(f.root, f.entry.sha256 + ".blob"), std::string(f.mesh.size(), 'z')));
    CHECK(!history_download(f.history, f.entry, target) && !fs::exists(target));
    CHECK(f.run(RestoreChoice::Both) == RevisionResult::Failed);
    CHECK(f.preparations == 0 && f.engine == "engine before" && f.source == "source before");
    CHECK(f.journal.record() && f.journal.record()->confirmed.revision == 4);
  });

  test("An expired selection cannot restore or download a replacement under the same revision", [] {
    RestoreFixture f;
    CHECK(f.init());
    CHECK(f.run(RestoreChoice::Review) == RevisionResult::Applied);
    CHECK(f.history.erase(f.entry.change));
    CHECK(f.history.store(f.entry.change, "different bytes"));
    const auto target = f.root + ".mesh";
    CHECK(!history_download(f.history, f.entry, target) && !fs::exists(target));
    CHECK(f.run(RestoreChoice::Both, 6) == RevisionResult::Failed);
    CHECK(f.preparations == 1 && f.engine == f.mesh && f.source == "source before");
    CHECK(!f.restore.allows_sync() && !f.restore.allows_geometry(10));
    CHECK(f.journal.record() && f.journal.record()->confirmed.revision == 5);
    CHECK(f.history.erase(f.entry.change) && f.history.store(f.entry.change, f.mesh));
    CHECK(f.run(RestoreChoice::Both, 6) == RevisionResult::Applied);
    CHECK(f.engine == f.mesh && f.source == f.mesh && f.restore.allows_sync());
  });
}
