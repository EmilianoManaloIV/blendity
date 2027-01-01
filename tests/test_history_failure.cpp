// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/history_failure.h"

namespace {

bool queue_edit(HistoryFailureQueue &queue, const std::string &stream, std::uint64_t revision = 2) {
  return queue.enqueue({stream, 1, "old"}, {stream, revision, "new"}, "original");
}

bool reject_backup(const ChangeRecord &, const std::string &) { return false; }

bool only_action(const std::vector<BackupResult> &batch, BackupAction action) {
  return batch.size() == 1 && batch.front().action == action;
}

}  // namespace

void test_history_failure() {
  test("Live Link keeps one failed mesh and retries it while 199 other edits arrive", [] {
    project_settings::Store settings;
    HistoryFailureQueue queue;
    std::map<std::string, std::string> meshes;
    for (int i = 0; i < 200; ++i) {
      const auto stream = "mesh_" + std::to_string(i);
      meshes[stream] = "original";
      CHECK(queue_edit(queue, stream));
    }
    int writes = 0;
    auto writer = [&](const ChangeRecord &record, const std::string &payload) {
      ++writes;
      CHECK(payload == meshes.at(record.stream));
      return record.stream != "mesh_83" || writes > 200;
    };
    int replaced = 0, warned = 0;
    for (const auto &result : queue.tick(settings, writer)) {
      if (result.action == BackupAction::Ready) {
        meshes.at(result.active.stream) = result.incoming.content_id;
        ++replaced;
        continue;
      }
      CHECK(result.action == BackupAction::Retry);
      CHECK(result.warning.find("mesh_83") != std::string::npos);
      ++warned;
    }
    CHECK(writes == 200 && replaced == 199 && warned == 1);
    CHECK(queue.pending() == 1 && meshes.at("mesh_83") == "original");
    auto retry = queue.tick(settings, writer);
    CHECK(only_action(retry, BackupAction::Ready));
    if (!retry.empty()) CHECK(retry.front().incoming.stream == "mesh_83");
    CHECK(writes == 201 && queue.pending() == 0);
    CHECK(queue.tick(settings, writer).empty());
  });

  test("Live Link waits for a choice and allows one retry, skip or explicit replacement", [] {
    project_settings::Store settings;
    CHECK(settings.set("backup_failure", "ask"));
    HistoryFailureQueue queue;
    int writes = 0;
    auto writer = [&](const ChangeRecord &, const std::string &) { ++writes; return false; };
    CHECK(queue_edit(queue, "wall"));
    auto prompt = queue.tick(settings, writer);
    CHECK(only_action(prompt, BackupAction::Prompt));
    if (prompt.empty()) return;
    CHECK(!prompt.front().warning.empty());
    CHECK(queue_edit(queue, "wall"));
    CHECK(only_action(queue.tick(settings, writer), BackupAction::Prompt));
    CHECK(writes == 1);
    CHECK(queue.answer(prompt.front(), BackupChoice::Retry));
    CHECK(!queue.answer(prompt.front(), BackupChoice::Overwrite));
    auto again = queue.tick(settings, writer);
    CHECK(only_action(again, BackupAction::Prompt) && writes == 2);
    if (again.empty()) return;
    CHECK(!queue.answer(prompt.front(), BackupChoice::Overwrite));
    CHECK(queue.answer(again.front(), BackupChoice::Skip));
    CHECK(only_action(queue.tick(settings, writer), BackupAction::Skipped));
    CHECK(queue.pending() == 0 && writes == 2);
    CHECK(queue_edit(queue, "wall", 3));
    auto later = queue.tick(settings, writer);
    if (later.empty()) { CHECK(false); return; }
    CHECK(queue.answer(later.front(), BackupChoice::Overwrite));
    CHECK(only_action(queue.tick(settings, writer), BackupAction::Overwrite));
    CHECK(writes == 3 && queue.pending() == 0);
    CHECK(!queue.answer(later.front(), BackupChoice::Overwrite));
    CHECK(queue.tick(settings, writer).empty());
  });

  test("Live Link asks only for the failed mesh and releases it after a successful retry", [] {
    project_settings::Store settings;
    CHECK(settings.set("backup_failure", "ask"));
    HistoryFailureQueue queue;
    CHECK(queue_edit(queue, "wall"));
    CHECK(queue_edit(queue, "floor"));
    bool recovered = false;
    auto writer = [&](const ChangeRecord &record, const std::string &) {
      return recovered || record.stream == "floor";
    };
    auto batch = queue.tick(settings, writer);
    CHECK(batch.size() == 2 && queue.pending() == 1);
    for (const auto &result : batch) {
      if (result.active.stream == "floor") {
        CHECK(result.action == BackupAction::Ready);
        CHECK(!queue.answer(result, BackupChoice::Overwrite));
      } else {
        CHECK(result.action == BackupAction::Prompt);
        CHECK(queue.answer(result, BackupChoice::Retry));
      }
    }
    recovered = true;
    CHECK(only_action(queue.tick(settings, writer), BackupAction::Ready));
    CHECK(queue.pending() == 0);
  });

  test("Live Link pauses the whole batch including later arrivals until storage recovers", [] {
    project_settings::Store settings;
    CHECK(settings.set("backup_failure", "pause"));
    HistoryFailureQueue queue;
    CHECK(queue_edit(queue, "a"));
    CHECK(queue_edit(queue, "z"));
    bool recovered = false;
    auto writer = [&](const ChangeRecord &record, const std::string &) {
      return recovered || record.stream != "z";
    };
    auto batch = queue.tick(settings, writer);
    CHECK(batch.size() == 2 && queue.pending() == 2);
    for (const auto &result : batch) {
      CHECK(result.action == BackupAction::Paused);
      if (result.active.stream == "z") CHECK(!result.warning.empty());
    }
    CHECK(queue_edit(queue, "b"));
    CHECK(queue.tick(settings, writer).size() == 3 && queue.pending() == 3);
    recovered = true;
    batch = queue.tick(settings, writer);
    CHECK(batch.size() == 3 && queue.pending() == 0);
    for (const auto &result : batch) CHECK(result.action == BackupAction::Ready);
  });

  test("Live Link rejects stale backups and never transfers overwrite consent to another edit", [] {
    project_settings::Store settings;
    CHECK(settings.set("backup_failure", "ask"));
    HistoryFailureQueue queue;
    CHECK(!queue_edit(queue, ""));
    CHECK(!queue_edit(queue, "wall", 1));
    CHECK(!queue.enqueue({"wall", 1, "old"}, {"wall", 2, "new"}, ""));
    CHECK(!queue.enqueue({"wall", 1, "old"}, {"floor", 2, "new"}, "original"));
    CHECK(queue_edit(queue, "wall"));
    auto old = queue.tick(settings, reject_backup);
    if (old.empty()) { CHECK(false); return; }
    CHECK(queue.answer(old.front(), BackupChoice::Overwrite));
    CHECK(queue_edit(queue, "wall", 3));
    CHECK(!queue_edit(queue, "wall", 2));
    CHECK(!queue.enqueue({"wall", 1, "old"}, {"wall", 3, "conflict"}, "original"));
    CHECK(only_action(queue.tick(settings, reject_backup), BackupAction::Prompt));
    CHECK(!queue.answer(old.front(), BackupChoice::Overwrite));
    queue.cancel("wall");
    CHECK(queue_edit(queue, "wall"));
    auto fresh = queue.tick(settings, reject_backup);
    if (fresh.empty()) { CHECK(false); return; }
    CHECK(!queue.answer(old.front(), BackupChoice::Overwrite));
    CHECK(queue.answer(fresh.front(), BackupChoice::Overwrite));
    CHECK(settings.set("backup_failure", "pause"));
    CHECK(only_action(queue.tick(settings, reject_backup), BackupAction::Paused));
  });

  test("Live Link retries a missing cache with the original mesh bytes", [] {
    project_settings::Store settings;
    HistoryFailureQueue queue;
    const ChangeRecord active{"door", 5, "original"};
    const std::string payload("old\0mesh", 8);
    CHECK(queue.enqueue(active, {"door", 6, "replacement"}, payload));
    LinkHistory unavailable("");
    CHECK(only_action(queue.tick(settings, unavailable), BackupAction::Retry));
    LinkHistory cache(std::filesystem::absolute(std::filesystem::u8path(test_dir()) / "history_failure").u8string());
    CHECK(only_action(queue.tick(settings, cache), BackupAction::Ready));
    std::string saved;
    CHECK(cache.read(active, saved) && saved == payload);
  });

  test("A backup decision cannot release an identical pending edit in another project", [] {
    project_settings::Store settings;
    CHECK(settings.set("backup_failure", "ask"));
    HistoryFailureQueue first, second;
    CHECK(queue_edit(first, "wall") && queue_edit(second, "wall"));
    auto a = first.tick(settings, reject_backup);
    auto b = second.tick(settings, reject_backup);
    if (a.size() != 1 || b.size() != 1) { CHECK(false); return; }
    CHECK(!second.answer(a.front(), BackupChoice::Overwrite));
    CHECK(!first.enqueue({"wall", 1, "old"}, {"wall", 3, "new"}, "changed baseline"));
    CHECK(first.answer(a.front(), BackupChoice::Skip));
    CHECK(only_action(first.tick(settings, reject_backup), BackupAction::Skipped));
    CHECK(only_action(second.tick(settings, reject_backup), BackupAction::Prompt));
    CHECK(second.answer(b.front(), BackupChoice::Overwrite));
    CHECK(only_action(second.tick(settings, reject_backup), BackupAction::Overwrite));
    CHECK(second.tick(settings, reject_backup).empty());
  });

  test("Pause rechecks earlier successes when a different backup becomes unavailable", [] {
    project_settings::Store settings;
    CHECK(settings.set("backup_failure", "pause"));
    HistoryFailureQueue queue;
    CHECK(queue_edit(queue, "wall") && queue_edit(queue, "floor"));
    std::string missing = "wall";
    auto write = [&](const ChangeRecord &r, const std::string &) { return r.stream != missing; };
    auto batch = queue.tick(settings, write);
    CHECK(batch.size() == 2 && queue.pending() == 2);
    for (const auto &r : batch) CHECK(r.action == BackupAction::Paused);
    CHECK(queue_edit(queue, "roof"));
    missing = "floor";
    batch = queue.tick(settings, write);
    CHECK(batch.size() == 3 && queue.pending() == 3);
    for (const auto &r : batch) CHECK(r.action == BackupAction::Paused);
    missing.clear();
    batch = queue.tick(settings, write);
    CHECK(batch.size() == 3 && queue.pending() == 0);
    for (const auto &r : batch) CHECK(r.action == BackupAction::Ready);
  });
}
