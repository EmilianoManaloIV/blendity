// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/git/a126_git_defaults.h"

void test_a126_git_defaults() {
  namespace git = bl::artist126::git;
  test("Artist Commit preserves partial staging and never replaces excluded staged files with new files", [] {
    bl::project_git::Result status;
    status.ok = status.has_repository = true;
    status.snapshot = "fixture";
    status.entries = {{'M', 'M', "room/door.mesh", {}}, {'?', '?', "room/new.png", {}}};
    const auto selected = git::select_changes(status);
    CHECK(selected.manual && selected.error.empty() && selected.snapshot == status.snapshot);
    CHECK(selected.paths == std::vector<std::string>{"room/door.mesh"});
    const auto excluded = git::select_changes(status, {"room/door.mesh"});
    CHECK(excluded.manual && excluded.paths.empty() && excluded.error.empty());
  });
  test("Artist Commit automatically includes eligible files but stops for conflicts or stale inventory", [] {
    bl::project_git::Result status;
    status.ok = status.has_repository = true;
    status.snapshot = "fixture";
    status.entries = {{' ', 'D', "gone.mesh", {}}, {'?', '?', "new.png", {}},
                      {'?', '?', "room/.BLENDITY-RECOVERY/copy.scene", {}},
                      {'?', '?', "room/.blendity-export-staging/temp.png", {}},
                      {' ', 'M', "room/preview.cache", {}},
                      {'?', '?', "room/Library/bake", {}}, {'?', '?', "Temp/import", {}}};
    status.ignored_paths = {"room/preview.cache"};
    const auto selected = git::select_changes(status);
    const std::vector<std::string> expected{"gone.mesh", "new.png"};
    CHECK(!selected.manual && selected.error.empty() && selected.paths == expected);
    status.entries[4].index = 'M';
    const auto manual = git::select_changes(status);
    CHECK(manual.manual && manual.paths == std::vector<std::string>{"room/preview.cache"});
    status.entries.push_back({'U', 'U', "conflict.scene", {}});
    CHECK(!git::select_changes(status).error.empty() && git::select_changes(status).paths.empty());
    status.ok = false;
    CHECK(!git::select_changes(status).error.empty());
  });
}
