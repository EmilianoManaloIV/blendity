// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/git/a126_git_scopes.h"

void test_a126_git_scopes() {
  namespace git = bl::artist126::git;
  test("Artist Commit previews project boundaries, separate features, metadata and linked files", [] {
    bl::project_git::Result status;
    status.ok = status.has_repository = true;
    status.snapshot = "fixture";
    status.entries = {{' ', 'M', "room/door.mesh", {}}, {'?', '?', "room/door.mesh.meta", {}},
                      {'?', '?', "room/brass.png", {}}, {'?', '?', "room-large/fixture.ies", {}},
                      {'?', '?', "shared/trim.mesh", {}}};
    git::ScopeRequest request;
    request.project_prefix = "room";
    request.scope = git::Scope::Feature;
    request.feature = "modeling";
    request.dependencies["room/door.mesh"] = {"room/brass.png", "shared/trim.mesh"};
    request.dependencies["shared/trim.mesh"] = {"room/door.mesh"};
    CHECK(git::scope_from_setting(git::scope_setting(request.scope)) == request.scope);
    CHECK(!git::scope_from_setting("unsupported"));
    const auto feature = git::preview_scope(status, request);
    const std::vector<std::string> selected{"room/door.mesh", "room/door.mesh.meta"};
    const std::vector<std::string> linked{"room/brass.png", "shared/trim.mesh"};
    const std::vector<std::string> outside{"room-large/fixture.ies", "shared/trim.mesh"};
    CHECK(feature.selection.error.empty() && feature.selection.paths == selected);
    CHECK(feature.related_metadata == std::vector<std::string>{"room/door.mesh.meta"});
    CHECK(feature.dependencies == linked && feature.outside_project == outside);

    request.scope = git::Scope::Project;
    CHECK(git::preview_scope(status, request).selection.paths.size() == 3);
    request.scope = git::Scope::All;
    CHECK(git::preview_scope(status, request).selection.paths.size() == 5);
    request.scope = git::Scope::Project;
    status.entries.back().index = 'M';
    const auto manual = git::preview_scope(status, request);
    CHECK(manual.selection.manual && manual.selection.paths == std::vector<std::string>{"shared/trim.mesh"});
    request.project_prefix = "../room";
    const auto invalid = git::preview_scope(status, request);
    CHECK(!invalid.selection.error.empty() && invalid.selection.paths.empty());
  });
}
