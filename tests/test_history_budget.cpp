// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/history_budget.h"
#include "../src/editor/history_session.h"

namespace {

LinkHistory budget_cache(const std::string &name) {
  const auto folder = "budget-" + name + "-" + std::to_string(test_run_stamp());
  return LinkHistory(std::filesystem::absolute(std::filesystem::u8path(test_dir()) / folder).u8string());
}

constexpr std::uint64_t ample_space = 1024 * 1024 * 1024;

}  // namespace

void test_history_budget() {
  test("Live Link reloads only the local engine preference for the open project", [] {
    namespace disk = std::filesystem;
    const auto root = disk::absolute(disk::u8path(test_dir()) /
                                     ("engine-prefs-" + std::to_string(test_run_stamp())));
    const auto prefs = (root / "prefs.txt").u8string();
    CHECK(fs::make_dirs((root / ".godot").u8string()));
    CHECK(fs::write_file((root / "project.godot").u8string(), "test"));
    Editor editor;
    editor.init_headless(900, 600);
    editor.prefs_for_test(prefs);
    const auto current = "history_engine_" + net::sha256(asset_root()) + "=" + root.u8string() + "\n";
    const auto other = "history_engine_" + net::sha256("another source") + "=" + root.u8string() + "\n";
    CHECK(fs::write_file(prefs, other + current));
    editor.load_prefs_for_test();
    CHECK(!editor.history_engine_for_test().empty());
    CHECK(editor.history_engine_for_test() == history_engine_directory(asset_root(), root.u8string()));
    editor.save_prefs_for_test();
    std::string saved;
    CHECK(fs::read_file(prefs, saved) && saved.find(current) != std::string::npos &&
          saved.find(other) != std::string::npos);
    CHECK(fs::write_file(prefs, other));
    editor.load_prefs_for_test();
    CHECK(editor.history_engine_for_test().empty());
  });

  test("An engine destination is initialized, unambiguous and separate for every source project", [] {
    namespace disk = std::filesystem;
    const auto root = disk::absolute(disk::u8path(test_dir()) /
                                     ("engine-project-" + std::to_string(test_run_stamp())));
    const auto project = (root / "source").u8string();
    CHECK(fs::make_dirs(project));
    CHECK(history_engine_directory(project, "relative").empty());
    for (const auto &engine : {"Unity", "Godot", "Unreal"}) {
      const auto folder = root / engine;
      const std::string name(engine);
      const auto cache = folder / (name == "Unity" ? "Library" : name == "Godot" ? ".godot" : "Saved");
      const auto marker = folder / (name == "Unity" ? "ProjectSettings/ProjectVersion.txt" :
                                    name == "Godot" ? "project.godot" : "Room.uproject");
      CHECK(fs::make_dirs(marker.parent_path().u8string()));
      CHECK(fs::write_file(marker.u8string(), "test"));
      CHECK(history_engine_directory(project, folder.u8string()).empty());
      CHECK(fs::make_dirs(cache.u8string()));
      const auto path = history_engine_directory(project, folder.u8string());
      CHECK(!path.empty() && !fs::exists(path));
      CHECK(disk::u8path(path).parent_path() == disk::canonical(cache) / "Blendity/mesh-history");
      CHECK(path != history_engine_directory((root / "other").u8string(), folder.u8string()));
      CHECK(fs::write_file((folder / "Another.uproject").u8string(), "test"));
      CHECK(history_engine_directory(project, folder.u8string()).empty());
    }
    const auto imported = root / "Assets" / "nested";
    CHECK(fs::make_dirs((imported / ".godot").u8string()));
    CHECK(fs::write_file((imported / "project.godot").u8string(), "test"));
    CHECK(history_engine_directory(project, imported.u8string()).empty());
  });

  test("A locally selected engine cache receives the old mesh only in engine mode", [] {
    namespace disk = std::filesystem;
    namespace hs = history_session;
    const auto root = disk::absolute(disk::u8path(test_dir()) /
                                     ("engine-session-" + std::to_string(test_run_stamp())));
    const auto project = (root / "source").u8string();
    CHECK(fs::make_dirs(project));
    CHECK(fs::make_dirs((root / ".godot").u8string()));
    CHECK(fs::write_file((root / "project.godot").u8string(), "test"));
    const auto path = history_engine_directory(project, root.u8string());
    CHECK(!path.empty());
    hs::Session session((root / "prefs").u8string(), project);
    session.engine_cache(path);
    CHECK(session.release("wall", 1, "first") == hs::Decision::Send);
    CHECK(session.release("wall", 2, "second") == hs::Decision::Send);
    CHECK(!fs::exists(path));
    project_settings::Store settings;
    CHECK(settings.read(project) && settings.set("history_storage", "engine") && settings.write(project));
    CHECK(session.release("wall", 3, "third") == hs::Decision::Send);
    LinkHistory engine(path);
    std::vector<LinkHistoryEntry> rows;
    CHECK(engine.list(rows) && rows.size() == 1);
    if (rows.size() != 1) return;
    std::string bytes;
    CHECK(rows[0].change.revision == 2 && engine.read(rows[0].change, bytes) && bytes == "second");
    session.engine_cache({});
    CHECK(session.release("wall", 4, "fourth") == hs::Decision::Retry);
  });

  test("History keeps recently opened versions and charges a shared mesh only once", [] {
    auto cache = budget_cache("shared");
    project_settings::Store settings;
    CHECK(settings.set("history_budget_bytes", "6"));
    const ChangeRecord a{"wall", 1, "a"}, b{"floor", 1, "b"}, c{"wall", 2, "c"};
    CHECK(cache.store(a, "one"));
    CHECK(cache.store(b, "two"));
    CHECK(cache.store(c, "one"));
    CHECK(trim_history(cache, settings, {}, ample_space) == HistoryTrim::WithinBudget);
    std::vector<LinkHistoryEntry> rows;
    CHECK(cache.list(rows) && rows.size() == 3);
    std::string bytes;
    CHECK(cache.read(a, bytes));
    CHECK(settings.set("history_budget_bytes", "3"));
    CHECK(trim_history(cache, settings, {}, ample_space) == HistoryTrim::WithinBudget);
    CHECK(!cache.read(b, bytes));
    CHECK(cache.read(c, bytes) && bytes == "one");
    CHECK(cache.read(a, bytes) && bytes == "one");
  });

  test("Per-mesh counts spare unrelated history and exclude the active version", [] {
    auto cache = budget_cache("counts");
    project_settings::Store settings;
    CHECK(settings.set("history_budget_bytes", "2"));
    const ChangeRecord floor{"floor", 1, "f"}, a{"wall", 1, "a"}, b{"wall", 2, "b"};
    const ChangeRecord active{"wall", 3, "now"};
    CHECK(cache.store(floor, "f"));
    CHECK(cache.store(a, "a"));
    CHECK(cache.store(b, "b"));
    CHECK(cache.store(active, "current"));
    HistoryLimits limits;
    limits.active.emplace("wall", 3);
    limits.counts["wall"] = 1;
    std::string bytes;
    CHECK(cache.read(a, bytes));
    CHECK(trim_history(cache, settings, limits, ample_space) == HistoryTrim::WithinBudget);
    CHECK(cache.read(floor, bytes));
    CHECK(cache.read(a, bytes));
    CHECK(!cache.read(b, bytes));
    limits.counts["wall"] = 0;
    CHECK(trim_history(cache, settings, limits, ample_space) == HistoryTrim::WithinBudget);
    CHECK(!cache.read(a, bytes));
    CHECK(cache.read(active, bytes) && bytes == "current");
  });

  test("Adaptive history shrinks on low disk and never removes frozen or active geometry", [] {
    auto cache = budget_cache("disk");
    project_settings::Store settings;
    const ChangeRecord a{"wall", 1, "a"}, b{"wall", 2, "b"}, c{"wall", 3, "c"};
    CHECK(cache.store(a, "frozen"));
    CHECK(cache.store(b, "old"));
    CHECK(cache.store(c, "active"));
    HistoryLimits limits;
    limits.frozen.emplace("wall", 1);
    limits.active.emplace("wall", 3);
    CHECK(trim_history(cache, settings, limits, ample_space) == HistoryTrim::WithinBudget);
    std::string bytes;
    CHECK(cache.read(b, bytes));
    CHECK(trim_history(cache, settings, limits, 0) == HistoryTrim::Protected);
    CHECK(!cache.read(b, bytes));
    limits.counts["wall"] = 0;
    CHECK(trim_history(cache, settings, limits, ample_space) == HistoryTrim::Protected);
    CHECK(cache.read(a, bytes) && bytes == "frozen");
    CHECK(cache.read(c, bytes) && bytes == "active");
  });

  test("Adaptive history keeps one tenth above the reserve and refuses unknown disk space", [] {
    auto cache = budget_cache("adaptive");
    project_settings::Store settings;
    const ChangeRecord a{"wall", 1, "a"}, b{"wall", 2, "b"};
    CHECK(cache.store(a, "old"));
    CHECK(cache.store(b, "new"));
    HistoryLimits limits;
    limits.counts["wall"] = 0;
    CHECK(trim_history(cache, settings, limits, UINT64_MAX) == HistoryTrim::Failed);
    std::vector<LinkHistoryEntry> rows;
    CHECK(cache.list(rows) && rows.size() == 2);
    constexpr std::uint64_t reserve = 64 * 1024 * 1024;
    CHECK(trim_history(cache, settings, {}, reserve + 24) == HistoryTrim::WithinBudget);
    std::string bytes;
    CHECK(!cache.read(a, bytes));
    CHECK(cache.read(b, bytes) && bytes == "new");
  });

  test("Disk headroom constrains explicit history budgets and repeated trimming is stable", [] {
    auto cache = budget_cache("reserve");
    project_settings::Store settings;
    CHECK(settings.set("history_budget_bytes", "100"));
    const ChangeRecord a{"wall", 1, "a"}, b{"wall", 2, "b"};
    CHECK(cache.store(a, "old"));
    CHECK(cache.store(b, "new"));
    constexpr std::uint64_t reserve = 64 * 1024 * 1024;
    CHECK(trim_history(cache, settings, {}, reserve - 3) == HistoryTrim::WithinBudget);
    CHECK(trim_history(cache, settings, {}, reserve) == HistoryTrim::WithinBudget);
    std::string bytes;
    CHECK(!cache.read(a, bytes));
    CHECK(cache.read(b, bytes) && bytes == "new");
  });

  test("History writes only selected recovery copies and safely retries a missing destination", [] {
    auto local = budget_cache("local"), project = budget_cache("project"), engine = budget_cache("engine");
    project_settings::Store settings;
    const ChangeRecord a{"wall", 1, "a"}, b{"wall", 2, "b"}, c{"wall", 3, "c"};
    std::string bytes;
    CHECK(distribute_history(settings, a, "a", local, &project, &engine) == HistoryWrite::Stored);
    CHECK(local.read(a, bytes) && !project.read(a, bytes) && !engine.read(a, bytes));
    CHECK(settings.set("history_storage", "project"));
    CHECK(distribute_history(settings, b, "b", local) == HistoryWrite::CopyFailed);
    CHECK(local.read(b, bytes) && bytes == "b");
    CHECK(distribute_history(settings, b, "b", local, &project, &engine) == HistoryWrite::Stored);
    CHECK(project.read(b, bytes) && bytes == "b" && !engine.read(b, bytes));
    CHECK(settings.set("history_storage", "engine"));
    CHECK(distribute_history(settings, c, "c", local, &project, &engine) == HistoryWrite::Stored);
    CHECK(engine.read(c, bytes) && bytes == "c" && !project.read(c, bytes));
    CHECK(local.read(c, bytes) && bytes == "c");
    LinkHistory invalid("");
    CHECK(distribute_history(settings, a, "a", invalid, &project, &engine) == HistoryWrite::LocalFailed);
    CHECK(!engine.read(a, bytes));
    CHECK(trim_history(invalid, settings, {}, 0) == HistoryTrim::Failed);
  });

  test("Selecting the local folder as the portable cache cannot claim a second backup", [] {
    auto local = budget_cache("same-root");
    auto portable = local;
    project_settings::Store settings;
    CHECK(settings.set("history_storage", "project"));
    const ChangeRecord a{"wall", 1, "first"};
    CHECK(distribute_history(settings, a, "mesh", local, &portable) == HistoryWrite::CopyFailed);
    std::string bytes;
    CHECK(local.read(a, bytes) && bytes == "mesh");
  });

  test("An engine cache spelled with a trailing dot component is still the local directory", [] {
    const auto root = std::filesystem::absolute(std::filesystem::u8path(test_dir()) /
                                               ("engine-alias-" + std::to_string(test_run_stamp())));
    LinkHistory local(root.u8string()), alias((root / ".").u8string());
    auto independent = budget_cache("independent");
    project_settings::Store settings;
    CHECK(settings.set("history_storage", "engine"));
    const ChangeRecord a{"wall", 1, "first"};
    CHECK(distribute_history(settings, a, "mesh", local, nullptr, &alias) == HistoryWrite::CopyFailed);
    std::string bytes;
    CHECK(local.read(a, bytes) && bytes == "mesh");
    CHECK(distribute_history(settings, a, "mesh", local, nullptr, &independent) == HistoryWrite::Stored);
    CHECK(local.erase(a));
    CHECK(independent.read(a, bytes) && bytes == "mesh");
  });

  test("Zero retention removes only eligible references to shared frozen geometry", [] {
    auto cache = budget_cache("shared-frozen");
    const ChangeRecord a{"wall", 1, "a"}, b{"roof", 1, "b"}, c{"wall", 2, "c"};
    CHECK(cache.store(a, "same") && cache.store(b, "same") && cache.store(c, "live"));
    HistoryLimits limits;
    limits.frozen.emplace("roof", 1);
    limits.active.emplace("wall", 2);
    limits.counts["wall"] = 0;
    project_settings::Store settings;
    CHECK(settings.set("history_budget_bytes", "3"));
    CHECK(trim_history(cache, settings, limits, ample_space) == HistoryTrim::Protected);
    std::string bytes;
    CHECK(!cache.read(a, bytes));
    CHECK(cache.read(b, bytes) && bytes == "same");
    CHECK(cache.read(c, bytes) && bytes == "live");
    CHECK(settings.set("history_budget_bytes", "4"));
    CHECK(trim_history(cache, settings, limits, ample_space) == HistoryTrim::WithinBudget);
  });
}
