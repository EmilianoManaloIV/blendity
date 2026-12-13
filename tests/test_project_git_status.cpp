// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/project_git_status.h"

void run_project_git_status_tests() {
  using namespace bl::project_git;
  using namespace std::string_literals;

  test("Version Control reads staged and unstaged paths without splitting on line breaks", [] {
    std::vector<StatusEntry> entries;
    std::string error;
    CHECK(parse_status("MM Scenes/main scene.scene\0R  Scenes/new.scene\0Scenes/old.scene\0"
                       "?? -note\nnext.txt\0UU Scenes/conflict.scene\0"s, entries, error));
    CHECK(entries.size() == 4);
    if (entries.size() != 4) return;
    CHECK(entries[0].index == 'M' && entries[0].working_tree == 'M');
    CHECK(entries[0].path == "Scenes/main scene.scene");
    CHECK(entries[1].path == "Scenes/new.scene" && entries[1].original_path == "Scenes/old.scene");
    CHECK(entries[2].path == "-note\nnext.txt");
    CHECK(entries[3].conflicted() && !entries[0].conflicted());
    CHECK(error.empty());
  });

  test("Version Control keeps the last complete status when Git returns a truncated record", [] {
    std::vector<StatusEntry> entries{{'?', '?', "previous.scene", {}}};
    std::string error;
    CHECK(!parse_status("R  new.scene\0"s, entries, error));
    CHECK(!error.empty() && entries.size() == 1 && entries[0].path == "previous.scene");
    CHECK(!parse_status("M  incomplete.scene", entries, error));
    CHECK(!parse_status("?M invalid.scene\0"s, entries, error));
    CHECK(parse_status({}, entries, error));
    CHECK(entries.empty() && error.empty());
  });

  test("Version Control distinguishes the project root from a containing checkout", [] {
    const auto parent = std::filesystem::absolute(std::filesystem::u8path(test_dir())) / "git-editor-root";
    const auto project = parent / "Project Folder";
    std::filesystem::create_directories(project);
    CHECK(same_root(project, parent / "." / "Project Folder"));
    CHECK(!same_root(project, parent));
    CHECK(!same_root(project, project / "missing"));
    CHECK(!same_root(project, "Project Folder"));
  });
}
