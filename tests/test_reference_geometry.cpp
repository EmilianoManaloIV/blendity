// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/json.h"
#include "../src/scene/reference_geometry.h"

#include <limits>

void tests_reference_geometry()
{
  using reference_geometry::extract;
  using reference_geometry::read_world;
  const std::string text = R"({
    "world":[-2,0,0,0, 0.5,3,0,0, 0,0,1,0, 7,8,9,1],
    "positions":[0,0,0, 1,0,0, 1,2,0.25, 0,1,0],
    "triangles":[0,1,2, 0,2,3],
    "materials":["red","blue"],"face_material":[1,0],"colors":[1,0,0,1],
    "scripts":["Run"],"trigger":true,"light":{"power":50},"camera":true
  })";
  JsonParser parser{text.data(), text.data() + text.size()};
  const Json row = parser.value();
  const auto world = read_world(row);

  const link_identity::Scope scope{"artist", "main", "room"};
  const link_identity::Target target{scope, "nestedPanel", "renderer", "mesh_panel"};
  const auto source = reference_identity::identify("Unity", scope, target, reference_identity::Origin::Native,
                                                   world.value_or(Mat4{}));

  test("R2 nested prefab keeps its evaluated local surface and full world matrix", [&] {
    CHECK(parser.ok && world && source);
    if (!world || !source) return;
    auto copy = extract(*source, row);
    CHECK(copy && copy->mesh);
    if (!copy || !copy->mesh) return;
    CHECK(copy->placement.placement == source->placement && copy->placement.mesh == source->mesh);
    const Mesh &mesh = *copy->mesh;
    CHECK(mesh.face_offsets == std::vector<uint32_t>({0, 3, 6}));
    CHECK(mesh.corner_verts == std::vector<uint32_t>({0, 1, 2, 0, 2, 3}));
    CHECK(mesh.positions.size() == 4);
    if (mesh.positions.size() != 4) return;
    const Vec3 p = mesh.positions[2];
    CHECK(p.x == 1 && p.y == 2 && p.z == 0.25f);
    const Vec3 placed = copy->placement.world.point(p);
    CHECK(placed.x == 6 && placed.y == 14 && placed.z == 9.25f);
    CHECK(mesh.face_material.empty() && mesh.color_attributes.empty() && mesh.uvs.empty());
    CHECK(mesh.shape_keys.empty() && !mesh.contacts);
    auto again = extract(*source, row);
    CHECK(again && again->mesh && again->mesh != copy->mesh);
    copy->mesh->positions[2].x = 42;
    CHECK(again && again->mesh && again->mesh->positions.size() == 4 && again->mesh->positions[2].x == 1);
    CHECK(row["positions"][6].num == 1);
  });

  test("R2 an invalid replacement leaves the previous reference intact", [&] {
    CHECK(parser.ok && world && source && row.obj.size() >= 3);
    if (!parser.ok || !world || !source || row.obj.size() < 3) return;
    const auto previous = extract(*source, row);
    CHECK(!extract(*source, Json{}));
    auto stale = *source;
    stale.world.m[12] += 1;
    CHECK(!extract(stale, row));
    for (size_t field = 0; field < 3; ++field) {
      Json bad = row;
      auto &values = bad.obj[field].second.arr;
      values.back().num = std::numeric_limits<double>::quiet_NaN();
      CHECK(!extract(*source, bad));
      values.back().type = Json::Bool;
      CHECK(!extract(*source, bad));
      values.pop_back();
      CHECK(!extract(*source, bad));
      values.clear();
      CHECK(!extract(*source, bad));
    }
    for (double index : {-1.0, 0.5, 2.0, 4.0, 1e100}) {
      Json bad = row;
      bad.obj[2].second.arr.back().num = index;
      CHECK(!extract(*source, bad));
    }
    Json bad = row;
    bad.obj[0].second.arr[3].num = 0.5;
    CHECK(!read_world(bad));
    bad = row;
    bad.obj[1].second.arr[0].num = 1e100;
    CHECK(!extract(*source, bad));
    CHECK(previous && previous->mesh && previous->mesh->face_count() == 2);
  });

  test("R2 missing keys and overflowing world coordinates cannot replace a valid panel", [&] {
    CHECK(source && row.obj.size() >= 3);
    if (!source || row.obj.size() < 3) return;
    auto incomplete = *source;
    incomplete.mesh.clear();
    CHECK(!extract(incomplete, row));
    incomplete = *source;
    incomplete.placement.clear();
    CHECK(!extract(incomplete, row));
    Json large = row;
    large.obj[1].second.arr[3].num = std::numeric_limits<float>::max();
    CHECK(!extract(*source, large));
    auto valid = extract(*source, row);
    CHECK(valid && valid->mesh && valid->mesh->face_count() == 2);
  });
}
