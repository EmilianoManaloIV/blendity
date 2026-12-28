// SPDX-License-Identifier: GPL-2.0-or-later
// Compile this file with BlendityLinkProtocol.cpp and BLENDITY_SCENE_PROTOCOL_PROBE for the CPU fixture.
#if defined(BLENDITY_SCENE_PROTOCOL_PROBE)
#include "BlendityLinkProtocol.h"
#include "BlenditySceneFixture.h"
#include <cassert>
#include <cstdio>
#include <limits>
#include <string>
int main()
{
  using namespace BlenditySceneFixture;
  using namespace blendity_link;
  GlbMesh mesh;
  std::string error;
  auto stairs = Stairs(1.f);
  if (!read_glb(stairs.data(), stairs.size(), mesh, &error)) { std::fprintf(stderr, "%s\n", error.c_str()); return 1; }
  assert(mesh.slots == (std::vector<int>{1, 0}));
  assert(mesh.sections.size() == 2 && mesh.uvs1.size() == 12 && mesh.uvs1[0] == .125f && mesh.uvs1[6] == .625f);
  auto previous = mesh.positions[1];
  stairs.pop_back();
  assert(!read_glb(stairs.data(), stairs.size(), mesh, &error) && mesh.positions[1].y == previous.y);
  std::vector<uint8_t> deform;
  for (int i = 0; i < 18; ++i) Float(deform, i == 3 ? std::numeric_limits<float>::quiet_NaN() : 1.f);
  assert(!apply_deform(mesh, deform.data(), deform.size()) && mesh.positions[1].y == previous.y);
  deform.clear();
  for (int i = 0; i < 18; ++i) Float(deform, float(i) / 3.f);
  const auto uv = mesh.uvs1;
  assert(apply_deform(mesh, deform.data(), deform.size()) && mesh.uvs1 == uv && mesh.positions[4].x != 0);
  stairs = Stairs(2.f, false, false);
  assert(read_glb(stairs.data(), stairs.size(), mesh, &error) && mesh.sections.size() == 1 && mesh.uvs1.empty());
  stairs = Container(R"({"asset":{"version":"2.0"},"meshes":[]} junk)", {});
  assert(!read_glb(stairs.data(), stairs.size(), mesh, &error) && mesh.sections.size() == 1);
  stairs = Container(std::string(R"({"asset":{"version":"2.0"},"meshes":[]})") + " \t\r\n", {});
  assert(read_glb(stairs.data(), stairs.size(), mesh, &error) && mesh.sections.empty());
}
#endif
