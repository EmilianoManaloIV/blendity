// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/project_settings.h"
#include "../src/editor/artist126/settings/a126_settings_store.h"
#include "../src/scene/link_instances.h"

namespace {
using link_instances::Mode;
const link_identity::Scope room{"project", "main_id", "room"};

link_identity::Target wall(int index)
{
  return {room, std::to_string(10 + index), "mesh", "mesh_10"};
}

void copies_keep_their_placement_and_components()
{
  auto active = primitives::cube();
  GameObject copies[6];
  Mode modes[6]{};
  MeshFilter *filters[6];
  MeshRenderer *renderers[6];
  ColliderComponent *colliders[6];
  for (int i = 0; i < 6; ++i) {
    auto &copy = copies[i];
    copy.id = 10 + i;
    copy.set_local_position({float(i), 1, 2});
    copy.set_local_euler({0, float(15 * i), 0});
    copy.set_local_scale({2, float(i + 1), 1});
    filters[i] = copy.add<MeshFilter>();
    filters[i]->mesh = active;
    renderers[i] = copy.add<MeshRenderer>();
    renderers[i]->cast_shadows = false;
    colliders[i] = copy.add<ColliderComponent>();
    colliders[i]->radius = float(i + 1);
  }
  auto change = [&](int i, Mode desired) {
    CHECK(link_instances::apply(room, wall(i), desired, active, filters[i]->mesh, modes[i]));
    CHECK(modes[i] == desired);
    for (int j = 0; j < 6; ++j) {
      const auto &copy = copies[j];
      CHECK(copy.id == uint64_t(10 + j) && copy.components.size() == 3);
      CHECK(copy.local().position == Vec3(float(j), 1, 2));
      CHECK(copy.local().euler_hint == Vec3(0, float(15 * j), 0));
      CHECK(copy.local().scale == Vec3(2, float(j + 1), 1));
      CHECK(copy.mesh_filter() == filters[j]);
      CHECK(copy.mesh_renderer() == renderers[j] && !renderers[j]->cast_shadows);
      CHECK(copy.get<ColliderComponent>() == colliders[j] && colliders[j]->radius == float(j + 1));
      CHECK((filters[j]->mesh == active) == (modes[j] == Mode::Follow));
    }
  };
  const auto original = active->positions;
  change(4, Mode::Frozen);
  const auto held = filters[4]->mesh;
  active->positions.front().x += 2;
  active->touch();
  change(4, Mode::Frozen);
  CHECK(filters[4]->mesh == held && held->positions == original);
  change(4, Mode::Follow);
  CHECK(filters[4]->mesh->positions != original);
  change(5, Mode::Unlinked);
  const auto detached = filters[5]->mesh;
  change(4, Mode::Frozen);
  const auto before = active->positions;
  active->positions.front().y += 3;
  active->touch();
  change(5, Mode::Unlinked);
  CHECK(filters[5]->mesh == detached && detached->positions == before);
  CHECK(filters[4]->mesh != detached && filters[4]->mesh->positions == before);
  CHECK(!link_instances::apply(room, wall(5), Mode::Follow, active, filters[5]->mesh, modes[5]));
  CHECK(filters[5]->mesh == detached && modes[5] == Mode::Unlinked);
  const auto frozen = filters[4]->mesh;
  change(4, Mode::Unlinked);
  CHECK(filters[4]->mesh == frozen);
}

void stale_bindings_keep_their_mesh()
{
  auto active = primitives::cube();
  auto placed = active;
  Mode mode = Mode::Follow;
  auto stale = wall(1);
  stale.scope.branch = "elsewhere";
  CHECK(!link_instances::apply(room, stale, Mode::Frozen, active, placed, mode));
  CHECK(!link_instances::apply(room, wall(1), Mode::Frozen, {}, placed, mode));
  CHECK(!link_instances::apply(room, wall(1), Mode::Unlinked, active, active, mode));
  CHECK(!link_instances::apply(room, wall(1), Mode::Frozen, primitives::cube(), placed, mode));
  CHECK(mode == Mode::Follow && placed == active);
}

void copy_choices_survive_project_reload()
{
  using artist126::settings::Scope;
  artist126::settings::Store choices;
  project_settings::Store project;
  const auto key = link_identity::keys(room, wall(4));
  CHECK(key.has_value());
  if (!key) return;
  CHECK(link_instances::requested(choices, room, wall(4)) == Mode::Follow);
  CHECK(project.set("backup_failure", "ask"));
  for (const auto mode : {Mode::Frozen, Mode::Follow, Mode::Unlinked}) {
    if (mode == Mode::Follow) CHECK(choices.reset(Scope::Object, key->placement, "instance_mode"));
    else CHECK(choices.set(Scope::Object, key->placement, "instance_mode", link_instances::name(mode)));
    CHECK(project.replace_legacy(choices.save()));
    project_settings::Store reopened;
    CHECK(reopened.load(project.save()));
    CHECK(reopened.get("backup_failure") == "ask");
    artist126::settings::Store loaded;
    CHECK(loaded.load(reopened.legacy_payload()));
    CHECK(link_instances::requested(loaded, room, wall(4)) == mode);
    CHECK(link_instances::requested(loaded, room, wall(5)) == Mode::Follow);
    CHECK(!link_instances::requested(loaded, {"project", "other", "room"}, wall(4)));
  }
}
}  // namespace

void tests_link_instances()
{
  test("Six copies keep their placement and components through freeze and unlink", copies_keep_their_placement_and_components);
  test("Stale bindings keep their mesh", stale_bindings_keep_their_mesh);
  test("Copy choices survive project reload", copy_choices_survive_project_reload);

  test("A frozen copy resumes the replacement source and unlink stays permanent", [] {
    auto original = primitives::cube();
    auto placed = original;
    Mode mode{};
    CHECK(mode == Mode::Follow);
    CHECK(link_instances::apply(room, wall(0), Mode::Frozen, original, placed, mode));
    const auto held = placed;
    auto replacement = primitives::cube();
    CHECK(!link_instances::apply(room, wall(0), Mode::Follow, {}, placed, mode));
    CHECK(link_instances::apply(room, wall(0), Mode::Frozen, replacement, placed, mode));
    CHECK(placed == held && placed != original && mode == Mode::Frozen);
    CHECK(link_instances::apply(room, wall(0), Mode::Follow, replacement, placed, mode));
    CHECK(placed == replacement && mode == Mode::Follow);
    CHECK(link_instances::apply(room, wall(0), Mode::Unlinked, replacement, placed, mode));
    const auto detached = placed;
    CHECK(!link_instances::apply(room, wall(0), Mode::Frozen, original, placed, mode));
    CHECK(!link_instances::apply(room, wall(0), Mode::Follow, original, placed, mode));
    CHECK(placed == detached && detached != replacement && mode == Mode::Unlinked);
  });
}
