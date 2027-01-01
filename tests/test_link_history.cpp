// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/link_history.h"

namespace {
std::string history_scratch() {
  return std::filesystem::absolute(std::filesystem::u8path(test_dir()) /
                                   ("history-" + std::to_string(test_run_stamp()))).u8string();
}
}  // namespace

void test_link_history() {
  test("Mesh history reopens binary backups and keeps one payload until the last version expires", [] {
    const auto root = history_scratch();
    const ChangeRecord first{"wall/../a", 1, "source \"one\""};
    const ChangeRecord second{first.stream, 2, "source two"};
    const std::string mesh("uv\0xyz", 6);
    LinkHistory cache(root);
    CHECK(cache.store(first, mesh));
    CHECK(cache.store(first, mesh));
    CHECK(cache.store(second, mesh));
    CHECK(!cache.store(first, "changed"));
    CHECK(!cache.store({first.stream, 1, "other"}, mesh));
    CHECK(fs::find_files(root, ".blob").size() == 1);
    LinkHistory reopened(root);
    std::vector<LinkHistoryEntry> rows;
    CHECK(reopened.list(rows) && rows.size() == 2);
    if (rows.size() != 2) return;
    CHECK(rows[0].sha256 == net::sha256(mesh) && rows[0].bytes == mesh.size());
    CHECK(LinkHistory::verify(rows[0], mesh));
    CHECK(!LinkHistory::verify(rows[0], "uv-xyz"));
    std::string bytes;
    CHECK(reopened.read(first, bytes) && bytes == mesh);
    CHECK(cache.list(rows) && rows.size() == 2 && rows[0].last_used > rows[1].last_used);
    CHECK(!cache.erase({first.stream, 1, "other"}));
    CHECK(cache.erase(first));
    CHECK(!cache.read(first, bytes));
    CHECK(cache.read(second, bytes) && bytes == mesh);
    CHECK(cache.erase(second));
    CHECK(fs::find_files(root, ".blob").empty());
    CHECK(cache.list(rows) && rows.empty());
  });

  test("A corrupt or missing mesh backup cannot replace the artist's current bytes", [] {
    const auto root = history_scratch();
    const ChangeRecord wall{"wall", 7, "saved"};
    LinkHistory cache(root);
    CHECK(cache.store(wall, "mesh"));
    CHECK(cache.store({"floor", 3, "good"}, "floor"));
    const auto blob = fs::join(root, net::sha256("mesh") + ".blob");
    std::string current = "untouched";
    CHECK(fs::write_file(blob, "mEsh"));
    CHECK(!cache.read(wall, current) && current == "untouched");
    CHECK(!cache.store(wall, "mesh"));
    CHECK(fs::remove_file(blob));
    CHECK(!cache.read(wall, current) && current == "untouched");
    CHECK(cache.read({"floor", 3, "good"}, current) && current == "floor");
    CHECK(fs::write_file(fs::join(root, "history-v1.index"), "partial"));
    std::vector<LinkHistoryEntry> rows;
    CHECK(!cache.list(rows));
    CHECK(!cache.store({"wall", 8, "new"}, "new"));
    CHECK(!cache.erase({"floor", 3, "good"}));
    CHECK(fs::find_files(root, ".blob").size() == 1);
  });

  test("Mesh history refuses incomplete revisions and imported folders before creating any files", [] {
    const auto root = history_scratch();
    const ChangeRecord wall{"wall", 9, "saved"};
    CHECK(!LinkHistory(fs::join(root, "aSsets/cache")).store(wall, "mesh"));
    CHECK(!LinkHistory(fs::join(root, "Content/History")).store(wall, "mesh"));
    CHECK(!LinkHistory(root).store({"wall", 0, "saved"}, "mesh"));
    CHECK(!LinkHistory(root).store(wall, ""));
    CHECK(!fs::exists(root));
  });

  test("A truncated shared backup leaves both selections and their access order unchanged", [] {
    const auto root = history_scratch();
    LinkHistory cache(root);
    const ChangeRecord a{"wall", 1, "first"}, b{"floor", 1, "second"};
    CHECK(cache.store(a, "shared") && cache.store(b, "shared"));
    std::vector<LinkHistoryEntry> before, after;
    CHECK(cache.list(before));
    const auto blob = fs::join(root, net::sha256("shared") + ".blob");
    CHECK(fs::write_file(blob, "share"));
    LinkHistory reopened(root);
    std::string output = "live";
    CHECK(!reopened.read(a, output) && output == "live");
    CHECK(!reopened.read(b, output) && output == "live");
    CHECK(!reopened.store({"roof", 1, "third"}, "shared"));
    CHECK(reopened.list(after));
    if (before.size() != 2 || after.size() != 2) { CHECK(false); return; }
    for (size_t i = 0; i < 2; ++i) {
      CHECK(before[i].change.stream == after[i].change.stream);
      CHECK(before[i].last_used == after[i].last_used);
    }
    CHECK(fs::write_file(blob, "shared"));
    CHECK(reopened.read(b, output) && output == "shared");
    CHECK(reopened.erase(a) && reopened.read(b, output));
    CHECK(reopened.erase(b) && !fs::exists(blob));
  });

  test("1714 Mesh history restores and expires a backup beyond the Windows path limit", [] {
    namespace disk = std::filesystem;
    auto root = disk::u8path(history_scratch());
    // Keep the directory itself accessible to the ordinary directory iterator.
    // The full digest and extension take the blob beyond the legacy limit.
    if (root.native().size() < 210)
      root /= std::string(210 - root.native().size(), 'a');
    const ChangeRecord wall{"wall", 1, "first"};
    const std::string mesh("uv\0xyz", 6);
    const auto blob = root / (net::sha256(mesh) + ".blob");
    CHECK(blob.native().size() > 260);
    CHECK(LinkHistory(root.u8string()).store(wall, mesh));
    LinkHistory reopened(root.u8string());
    std::vector<LinkHistoryEntry> rows;
    CHECK(reopened.list(rows) && rows.size() == 1 && rows.front().sha256 == net::sha256(mesh));
    std::string bytes;
    CHECK(reopened.read(wall, bytes) && bytes == mesh);
    CHECK(reopened.erase(wall));
    CHECK(reopened.list(rows) && rows.empty());
    CHECK(disk::is_regular_file(root / "history-v1.index"));
    for (const auto &entry : disk::directory_iterator(root))
      CHECK(entry.path().filename() == "history-v1.index");
  });
}
