// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../bridges/unreal/BlendityLiveLink/Source/BlendityLiveLink/Public/BlendityLinkProtocol.h"
#include "../../../bridges/unreal/BlendityLiveLink/Source/BlendityLiveLink/Private/Tests/BlenditySceneFixture.h"

namespace {

using blendity_link::GlbMesh;
using blendity_link::Message;
using BlenditySceneFixture::Container;
using BlenditySceneFixture::Float;
using BlenditySceneFixture::UInt;

// Two adjacent triangles split at a seam. Shared source IDs follow each side of the seam.
std::vector<uint8_t> linked_landing(float height, uint32_t second_section_last_index = 2) {
  std::vector<uint8_t> bytes;
  for (float value : {
         0.f, height, 0.f, 2.f, height, 0.f, 0.f, height, 1.f,
         2.f, height, 0.f, 2.f, height, 1.f, 0.f, height, 1.f,
         0.f, 0.f, .5f, 0.f, 0.f, .5f, .75f, 0.f, 1.f, .5f, .75f, .5f,
         .25f, .25f, .5f, .25f, .25f, .5f,
         0.f, 1.f, 2.f, 1.f, 3.f, 2.f}) {
    Float(bytes, value);
  }
  for (uint32_t index : {0u, 1u, 2u, 0u, 1u, second_section_last_index}) UInt(bytes, index);
  return Container(R"({
    "asset":{"version":"2.0"},
    "buffers":[{"byteLength":192}],
    "bufferViews":[
      {"buffer":0,"byteOffset":0,"byteLength":72},
      {"buffer":0,"byteOffset":72,"byteLength":48},
      {"buffer":0,"byteOffset":120,"byteLength":24},
      {"buffer":0,"byteOffset":144,"byteLength":24},
      {"buffer":0,"byteOffset":168,"byteLength":24}],
    "accessors":[
      {"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"},
      {"bufferView":0,"byteOffset":36,"componentType":5126,"count":3,"type":"VEC3"},
      {"bufferView":1,"componentType":5126,"count":3,"type":"VEC2"},
      {"bufferView":1,"byteOffset":24,"componentType":5126,"count":3,"type":"VEC2"},
      {"bufferView":2,"componentType":5126,"count":3,"type":"VEC2"},
      {"bufferView":3,"componentType":5126,"count":3,"type":"SCALAR"},
      {"bufferView":3,"byteOffset":12,"componentType":5126,"count":3,"type":"SCALAR"},
      {"bufferView":4,"componentType":5125,"count":3,"type":"SCALAR"},
      {"bufferView":4,"byteOffset":12,"componentType":5125,"count":3,"type":"SCALAR"}],
    "meshes":[{"primitives":[
      {"attributes":{"POSITION":0,"TEXCOORD_0":2,"_VERT":5},"indices":7,"extras":{"slot":3}},
      {"attributes":{"POSITION":1,"TEXCOORD_0":3,"TEXCOORD_1":4,"_VERT":6},"indices":8,"extras":{"slot":1}}]}]
  })", bytes);
}

bool read_landing(const std::vector<uint8_t> &bytes, GlbMesh &mesh) {
  return blendity_link::read_glb(bytes.data(), bytes.size(), mesh);
}

void check_section_uvs(const GlbMesh &mesh) {
  CHECK(mesh.slots == (std::vector<int>{3, 1}));
  CHECK(mesh.sections == (std::vector<std::vector<int>>{{0, 2, 1}, {3, 5, 4}}));
  CHECK(mesh.uvs == (std::vector<float>{0, 0, .5f, 0, 0, .5f, .75f, 0, 1, .5f, .75f, .5f}));
  CHECK(mesh.uvs1 == (std::vector<float>{0, 0, 0, 0, 0, 0, .25f, .25f, .5f, .25f, .25f, .5f}));
}

void test_mesh_replacement() {
  GlbMesh mesh;
  CHECK(read_landing(linked_landing(1.f), mesh));
  CHECK(mesh.vertex_count() == 6);

  blendity_link::Stream stream;
  auto replacement = linked_landing(3.f);
  std::string header = "{\"t\":\"mesh\",\"id\":42,\"bin\":" + std::to_string(replacement.size()) + "}\n";
  stream.feed(reinterpret_cast<const uint8_t *>(header.data()), header.size());
  stream.feed(replacement.data(), replacement.size() - 1);
  Message message;
  CHECK(!stream.next(message));
  CHECK(!stream.framing_error());
  if (mesh.vertex_count() == 6) CHECK(mesh.positions[4].z == 100);

  stream.feed(&replacement.back(), 1);
  CHECK(stream.next(message));
  CHECK(message.type == "mesh");
  CHECK(message.json["id"].id() == 42);
  CHECK(stream.pending() == 0);
  CHECK(read_landing(message.bin, mesh));
  check_section_uvs(mesh);
  CHECK(mesh.vertex_of == (std::vector<int>{0, 1, 2, 1, 3, 2}));
  CHECK(mesh.vertex_count() == 6);
  if (mesh.vertex_count() != 6) return;
  CHECK(mesh.positions[4].x == 100);
  CHECK(mesh.positions[4].y == -200);
  CHECK(mesh.positions[4].z == 300);

  // The first triangle is valid, but the second refers past its positions.
  CHECK(!read_landing(linked_landing(9.f, 3), mesh));
  check_section_uvs(mesh);
  CHECK(mesh.vertex_count() == 6);
  if (mesh.vertex_count() == 6) CHECK(mesh.positions[4].z == 300);
}

void test_deform_preserves_seam() {
  GlbMesh mesh;
  CHECK(read_landing(linked_landing(1.f), mesh));
  CHECK(mesh.vertex_count() == 6);
  if (mesh.vertex_count() != 6) return;

  std::vector<uint8_t> deform;
  for (float value : {0.f, 2.f, 0.f, 2.f, 2.f, 0.f, 0.f, 2.f, 1.f, 2.f, 3.f, 1.f}) {
    Float(deform, value);
  }
  CHECK(!blendity_link::apply_deform(mesh, deform.data(), deform.size() - 12));
  CHECK(mesh.vertex_count() == 6);
  if (mesh.vertex_count() != 6) return;
  CHECK(mesh.positions[0].z == 100);
  CHECK(mesh.positions[4].z == 100);
  check_section_uvs(mesh);

  CHECK(blendity_link::apply_deform(mesh, deform.data(), deform.size()));
  CHECK(mesh.vertex_count() == 6);
  if (mesh.vertex_count() != 6) return;
  CHECK(mesh.positions[1].x == mesh.positions[3].x);
  CHECK(mesh.positions[1].y == mesh.positions[3].y);
  CHECK(mesh.positions[1].z == 200);
  CHECK(mesh.positions[3].z == 200);
  CHECK(mesh.positions[4].z == 300);
  check_section_uvs(mesh);
}

void test_staircase_uv_replay() {
  GlbMesh mesh;
  const std::vector<float> uv0{0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1};
  const std::vector<float> uv1{.125f, .25f, .375f, .25f, .125f, .5f,
                              .625f, .25f, .875f, .25f, .625f, .5f};
  const auto check_corners = [&]() {
    CHECK(mesh.uvs == uv0);
    CHECK(mesh.sections == (std::vector<std::vector<int>>{{0, 2, 1}, {3, 5, 4}}));
    CHECK(mesh.positions.size() == 6);
    if (mesh.positions.size() != 6) return;
    for (int section = 0; section < 2; ++section) {
      for (int corner = 0; corner < 3; ++corner) {
        const auto pos = mesh.positions[section * 3 + corner];
        CHECK(pos.x == (corner == 2 ? 100.0 : 0.0));
        CHECK(pos.y == (corner == 1 ? -100.0 : 0.0));
        CHECK(pos.z == section * 100.0);
      }
    }
  };

  CHECK(read_landing(BlenditySceneFixture::Stairs(1.f), mesh));
  check_corners();
  CHECK(mesh.uvs1 == uv1);
  CHECK(read_landing(BlenditySceneFixture::Stairs(1.f, true, false), mesh));
  check_corners();
  CHECK(mesh.uvs1.empty());
}

void test_glb_json_tail() {
  GlbMesh mesh;
  CHECK(read_landing(linked_landing(1.f), mesh));

  // The same clear is applied only when its JSON chunk has legal padding.
  const std::string empty_mesh = R"({"asset":{"version":"2.0"},"meshes":[]})";
  CHECK(!read_landing(Container(empty_mesh + " junk", {}), mesh));
  CHECK(mesh.vertex_count() == 6);
  check_section_uvs(mesh);
  CHECK(read_landing(Container(empty_mesh + " ", {}), mesh));
  CHECK(mesh.vertex_count() == 0);
  CHECK(mesh.sections.empty());
}

}  // namespace

namespace bl::artist126::unreal {
void test_lighting();
}

void test_a126_unreal() {
  test("Unreal scene bridge applies complete replacement and keeps last good sections and UVs", test_mesh_replacement);
  test("Unreal scene bridge deforms shared source vertices without losing their UV seam", test_deform_preserves_seam);
  test("Unreal scene staircase replay retains every position and UV and retires UV1", test_staircase_uv_replay);
  test("Unreal scene bridge rejects junk after the GLB JSON object", test_glb_json_tail);
  bl::artist126::unreal::test_lighting();
}
