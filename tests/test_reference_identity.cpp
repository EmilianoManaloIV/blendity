// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/scene/reference_identity.h"

void tests_reference_identity()
{
  using reference_identity::identify;
  using reference_identity::Origin;
  const link_identity::Scope scope{"artist", "main", "room"};
  const link_identity::Target wall{scope, "wall1", "renderer", "mesh_panel"};

  test("R1 reference instances share geometry and keep separate world transforms", [&] {
    Mat4 world;
    world.at(0, 0) = -2;
    world.at(0, 1) = 0.5f;
    world.at(1, 3) = 3;
    const auto a = identify("Unity", scope, wall, Origin::Native, world);
    auto duplicate = wall;
    duplicate.object = "wall2";
    world.at(1, 3) = 7;
    const auto b = identify("Unity", scope, duplicate, Origin::Native, world);
    CHECK(a && b);
    if (!a || !b) return;
    CHECK(a->placement != b->placement && a->mesh == b->mesh);
    CHECK(a->world.at(1, 3) == 3 && b->world.at(1, 3) == 7);
    CHECK(a->world.at(0, 0) == -2 && a->world.at(0, 1) == 0.5f);

    const auto moved = identify("Unity", scope, wall, Origin::Native, world);
    CHECK(moved && moved->placement == a->placement && moved->world.at(1, 3) == 7);
    auto replacement = wall;
    replacement.asset = "mesh_stone";
    const auto changed = identify("Unity", scope, replacement, Origin::Native, world);
    CHECK(changed && changed->placement == a->placement && changed->mesh != a->mesh);
  });

  test("R1 reference reconnect keeps engines, scenes and components separate", [&] {
    std::set<std::string> placements, meshes;
    for (const char *engine : {"Unity", "Unreal", "Godot", "Blender"}) {
      auto target = wall;
      for (const char *scene : {"room", "room2"}) {
        target.scope.scene = scene;
        for (const char *component : {"renderer", "trim"}) {
          target.component = component;
          const auto row = identify(engine, target.scope, target, Origin::Native, {});
          const auto repeat = identify(engine, target.scope, target, Origin::Native, {});
          CHECK(row && repeat);
          if (!row || !repeat) return;
          CHECK(row->placement == repeat->placement && row->mesh == repeat->mesh);
          CHECK(placements.insert(row->placement).second);
          meshes.insert(row->mesh);
        }
      }
    }
    CHECK(placements.size() == 16 && meshes.size() == 8);
  });

  test("R1 reference skips generated or invalid placements without losing native siblings", [&] {
    auto other = wall;
    other.object = "wall2";
    CHECK(!identify("Godot", scope, other, Origin::Blendity, {}));
    CHECK(!identify("Godot", scope, other, Origin::Unknown, {}));
    CHECK(!identify("", scope, wall, Origin::Native, {}));
    CHECK(!identify("Godot/room", scope, wall, Origin::Native, {}));
    other.scope.scene = "elsewhere";
    CHECK(!identify("Godot", scope, other, Origin::Native, {}));
    other = wall;
    other.object.clear();
    CHECK(!identify("Godot", scope, other, Origin::Native, {}));
    other = wall;
    other.asset.clear();
    CHECK(!identify("Godot", scope, other, Origin::Native, {}));
    Mat4 malformed;
    malformed.at(3, 1) = 1;
    CHECK(!identify("Godot", scope, wall, Origin::Native, malformed));
    malformed = Mat4();
    malformed.at(2, 3) = std::numeric_limits<float>::quiet_NaN();
    CHECK(!identify("Godot", scope, wall, Origin::Native, malformed));
    CHECK(identify("Godot", scope, wall, Origin::Native, {}));
  });

  test("R1 reference rejects incomplete components and nonfinite or projective world matrices", [&] {
    auto target = wall;
    target.component.clear();
    CHECK(!identify("Unreal", scope, target, Origin::Native, {}));
    target = wall;
    target.scope.branch = "other";
    CHECK(!identify("Unreal", scope, target, Origin::Native, {}));
    for (int index = 0; index < 16; ++index) {
      Mat4 bad;
      bad.m[index] = std::numeric_limits<float>::infinity();
      CHECK(!identify("Unreal", scope, wall, Origin::Native, bad));
    }
    for (int col = 0; col < 4; ++col) {
      Mat4 bad;
      bad.at(3, col) = col == 3 ? 0.0f : 0.25f;
      CHECK(!identify("Unreal", scope, wall, Origin::Native, bad));
    }
    CHECK(identify("Unreal", scope, wall, Origin::Native, {}));
  });
}
