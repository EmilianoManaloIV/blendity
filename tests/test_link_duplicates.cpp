// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/scene/link_duplicates.h"

namespace {
namespace dup_mesh = bl::link_duplicates;

dup_mesh::Resource wall(const char *id)
{
  dup_mesh::Resource resource;
  resource.target = {{"room", "main", "floor"}, "west", "renderer", "mesh_wall"};
  resource.native_id = resource.created_id = id;
  resource.origin = dup_mesh::Origin::Generated;
  resource.delivery = "delivery_8";
  resource.revision = 8;
  resource.unchanged = true;
  resource.usage = dup_mesh::Usage::Unused;
  return resource;
}
}  // namespace

void tests_link_duplicates()
{
  using dup_mesh::Decision;
  using dup_mesh::reconcile;
  const auto active = wall("original");
  const auto scope = active.target.scope;

  test("L2 Live Link reconnect reuses the active mesh and isolates only a generated extra", [&] {
    CHECK(reconcile(scope, active, active) == Decision::Replay);
    auto extra = wall("extra");
    CHECK(reconcile(scope, active, extra) == Decision::Quarantine);
    extra.quarantined = true;
    CHECK(reconcile(scope, active, extra) == Decision::Keep);
    CHECK(reconcile(scope, extra, active) == Decision::Review);
    CHECK(active.native_id == "original" && !active.quarantined);
  });

  test("L2 Live Link preserves manual meshes, copies, placements, components and other levels", [&] {
    auto extra = wall("extra");
    extra.origin = dup_mesh::Origin::Manual;
    CHECK(reconcile(scope, active, extra) == Decision::Keep);
    extra.origin = dup_mesh::Origin::IntentionalCopy;
    CHECK(reconcile(scope, active, extra) == Decision::Keep);
    extra = wall("extra");
    extra.target.object = "east";
    CHECK(reconcile(scope, active, extra) == Decision::Keep);
    extra.target = active.target;
    extra.target.component = "collider";
    CHECK(reconcile(scope, active, extra) == Decision::Keep);
    extra.target = active.target;
    extra.lod = 1;
    CHECK(reconcile(scope, active, extra) == Decision::Keep);
  });

  test("L2 Live Link leaves stale or conflicting receipts for review on either side", [&] {
    auto review = [&](auto change) {
      auto extra = wall("extra");
      change(extra);
      CHECK(reconcile(scope, active, extra) == Decision::Review);
      CHECK(reconcile(scope, extra, active) == Decision::Review);
    };
    review([](auto &r) { r.origin = dup_mesh::Origin::Unknown; });
    review([](auto &r) { r.native_id = r.created_id = ""; });
    review([](auto &r) { r.created_id = "copied_stamp"; });
    review([](auto &r) { r.unchanged = false; });
    review([](auto &r) { r.delivery.clear(); });
    review([](auto &r) { r.delivery = "other_payload"; });
    review([](auto &r) { r.revision = 0; });
    review([](auto &r) { r.revision = 7; });
    review([](auto &r) { r.target.scope.branch = "other"; });
    review([](auto &r) { r.target.object.clear(); });
    review([](auto &r) { r.target.asset = "mesh_relinked"; });
    review([](auto &r) { r.lod = -1; });
  });

  test("L2 Live Link requires a complete reference check before quarantine", [&] {
    auto extra = wall("extra");
    extra.usage = dup_mesh::Usage::Referenced;
    CHECK(reconcile(scope, active, extra) == Decision::Review);
    extra.usage = dup_mesh::Usage::Unknown;
    CHECK(reconcile(scope, active, extra) == Decision::Review);
  });

  test("L2 Live Link never treats a conflicting receipt for the active native mesh as a replay", [&] {
    auto same = active;
    same.usage = dup_mesh::Usage::Referenced;
    CHECK(reconcile(scope, active, same) == Decision::Replay);
    same.delivery = "delivery_9";
    CHECK(reconcile(scope, active, same) == Decision::Review);
    same = active;
    same.target.asset = "mesh_door";
    CHECK(reconcile(scope, active, same) == Decision::Review);
    auto other = wall("extra");
    other.delivery = "invalid/token";
    auto current = active;
    current.delivery = other.delivery;
    CHECK(reconcile(scope, current, other) == Decision::Review);
    other = wall("extra");
    other.target.component.clear();
    CHECK(reconcile(scope, active, other) == Decision::Review);
  });
}
