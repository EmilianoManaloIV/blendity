// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/branch/a126_branch_actions.h"

namespace branch = bl::artist126::branch;
namespace git = bl::project_git;

namespace {

constexpr char changed_assets[] = "A\0Assets/new floor.blend\0M\0Assets/ceiling.blend\0"
                                  "T\0Assets/prop.blend\0D\0Assets/old stairs.blend\0";

}  // namespace

void test_a126_branch_actions() {
  test("Branch change previews preserve complete paths and reject partial output", [] {
    branch::AssetDelta delta;
    CHECK(branch::parse_asset_delta(std::string_view(changed_assets, sizeof(changed_assets) - 1), delta));
    CHECK(delta.additions == std::vector<std::string>{"Assets/new floor.blend"});
    CHECK((delta.changes == std::vector<std::string>{"Assets/ceiling.blend", "Assets/prop.blend"}));
    CHECK(delta.deletions == std::vector<std::string>{"Assets/old stairs.blend"});
    constexpr char truncated[] = "A\0Assets/partial.blend";
    constexpr char unknown[] = "M\0Assets/ceiling.blend\0R\0Assets/room.blend\0";
    for (const auto bad : {std::string_view(truncated, sizeof(truncated) - 1),
                           std::string_view(unknown, sizeof(unknown) - 1)}) {
      CHECK(!branch::parse_asset_delta(bad, delta));
      CHECK(delta.additions == std::vector<std::string>{"Assets/new floor.blend"});
      CHECK(delta.deletions == std::vector<std::string>{"Assets/old stairs.blend"});
    }
    CHECK(branch::parse_asset_delta({}, delta));
    CHECK(delta.additions.empty() && delta.changes.empty() && delta.deletions.empty());
  });

  test("Create, switch and merge previews keep the requested Git snapshot and identity", [] {
    git::Request request;
    request.snapshot = "reviewed-status";
    request.branch = "rooms";
    request.expected_branch_tip = "reviewed-target";

    for (const auto action : {git::Operation::CreateBranch, git::Operation::SwitchBranch,
                              git::Operation::MergeBranch}) {
      request.operation = action;
      int calls = 0;
      const auto preview = branch::preview_action(request, [&](const git::Request &sent, const std::atomic<bool> *) {
        ++calls;
        CHECK(sent.operation == git::Operation::PreviewBranch);
        CHECK(sent.branch_action == action);
        CHECK(sent.branch == "rooms");
        CHECK(sent.snapshot == "reviewed-status");
        CHECK(sent.expected_branch_tip == "reviewed-target");
        git::Result reply;
        reply.ok = true;
        reply.head_oid = "detached-source";
        reply.branch_target_oid = action == git::Operation::CreateBranch ? reply.head_oid : "reviewed-target";
        if (action != git::Operation::CreateBranch) reply.text.assign(changed_assets, sizeof(changed_assets) - 1);
        return reply;
      }, nullptr);
      CHECK(calls == 1);
      CHECK(preview.ok && !preview.stale);
      CHECK(preview.source == "detached-source");
      CHECK(preview.target == (action == git::Operation::CreateBranch ? "detached-source" : "reviewed-target"));
      CHECK(preview.delta.additions.size() == (action == git::Operation::CreateBranch ? 0 : 1));
    }

    const auto result = branch::actual_delta(request, "detached-source",
        [&](const git::Request &sent, const std::atomic<bool> *) {
          CHECK(sent.operation == git::Operation::BranchDelta);
          CHECK(sent.expected_head == "detached-source");
          git::Result reply;
          reply.ok = true;
          reply.head_oid = reply.branch_target_oid = "checked-out";
          reply.text.assign(changed_assets, sizeof(changed_assets) - 1);
          return reply;
        }, nullptr);
    CHECK(result.ok);
    CHECK(result.source == "detached-source");
    CHECK(result.target == "checked-out");
    CHECK(result.delta.deletions == std::vector<std::string>{"Assets/old stairs.blend"});
  });

  test("Rejected or cancelled branch operations expose no approved asset changes", [] {
    git::Request request;
    request.operation = git::Operation::MergeBranch;
    std::atomic<bool> cancelled{true};
    for (const auto *diagnostic : {"Cancelled", "Protected branch", "Divergent branch", "Stale snapshot"}) {
      const auto preview = branch::preview_action(request, [&](const git::Request &sent, const std::atomic<bool> *cancel) {
        CHECK(sent.operation == git::Operation::PreviewBranch);
        CHECK(cancel == &cancelled && cancel->load());
        git::Result reply;
        reply.error = diagnostic;
        reply.stale = reply.error == "Stale snapshot";
        reply.text.assign(changed_assets, sizeof(changed_assets) - 1);
        return reply;
      }, &cancelled);
      CHECK(!preview.ok);
      CHECK(preview.error == diagnostic);
      CHECK(preview.stale == (std::string_view(diagnostic) == "Stale snapshot"));
      CHECK(preview.delta.additions.empty() && preview.delta.changes.empty() && preview.delta.deletions.empty());
    }

    const auto incomplete = branch::preview_action(request, [](const git::Request &, const std::atomic<bool> *) {
      git::Result reply;
      reply.ok = true;
      reply.head_oid = "known-source";
      return reply;
    }, nullptr);
    CHECK(!incomplete.ok);
    CHECK(!incomplete.error.empty());
    CHECK(!branch::preview_action(request, {}, nullptr).ok);
  });
}
