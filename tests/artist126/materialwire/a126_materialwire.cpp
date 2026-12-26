// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/materialwire.h"
#include "../../../src/editor/artist126/material/a126_material_surfaces.h"
#include "../../../src/editor/artist126/material/a126_material_transfer.h"

void test_a126_materialwire() {
  using namespace bl::artist126::material;
  test("Live Link keeps same-name slots distinct and holds a renderer with an ambiguous owner", [] {
    auto a = std::make_shared<Material>();
    auto b = std::make_shared<Material>();
    a->name = b->name = "Brick";
    MeshRenderer renderer;
    renderer.materials = {a, nullptr, b, a};
    CHECK(a->live_link_token() != b->live_link_token());
    CHECK(transferable(&renderer));
    b->live_link_id_conflicted = true;
    CHECK(!transferable(&renderer));
    b->renew_live_link_id();
    CHECK(transferable(&renderer));
    b->live_link_id.clear();
    CHECK(!transferable(&renderer));
  });

  test("Live Link bake approval expires after edits, destination changes and policy changes", [] {
    Material m;
    m.procedural = int(Procedural::Checker);
    Transfer transfer;
    auto refresh = [&](int hash, const char *policy, const char *peers) {
      return transfer.refresh(m, std::string(m.live_link_token()), hash, policy, peers).action;
    };
    CHECK(refresh(1, "ask", "") == EffectAction::KeepPrevious);
    CHECK(refresh(1, "ask", "A") == EffectAction::Ask);
    const auto before = transfer.ticket;
    CHECK(refresh(2, "ask", "A") == EffectAction::Ask);
    CHECK(!transfer.answer(before, true));
    const auto edited = transfer.ticket;
    CHECK(transfer.answer(edited, true));
    CHECK(refresh(2, "ask", "A") == EffectAction::Bake);
    std::promise<std::string> late;
    transfer.pending = late.get_future();
    CHECK(!transfer.finish());
    CHECK(refresh(2, "ask", "B") == EffectAction::Ask);
    late.set_value("old pixels");
    CHECK(!transfer.finish());
    CHECK(!transfer.answer(edited, true));
    const auto reconnected = transfer.ticket;
    CHECK(refresh(2, "editable", "B") == EffectAction::ClosestNative);
    CHECK(refresh(2, "ask", "B") == EffectAction::Ask);
    CHECK(!transfer.answer(reconnected, true));
    CHECK(transfer.answer(transfer.ticket, false));
    CHECK(refresh(2, "ask", "B") == EffectAction::KeepPrevious);
    CHECK(refresh(2, "automatic", "B") == EffectAction::Bake);
  });

  test("Live Link only offers UV baking for supported procedural color", [] {
    Material m;
    CHECK(!can_bake_uv(m));
    m.procedural = int(Procedural::Noise);
    CHECK(can_bake_uv(m));
    m.normal_map.path = "Assets/Normal.png";
    CHECK(!can_bake_uv(m));
    m.normal_map.path.clear();
    m.mapping = 1;
    CHECK(!can_bake_uv(m));
    m.mapping = 0;
    m.vertex_color = true;
    CHECK(!can_bake_uv(m));
  });

  test("Blockout rejects a missing material slot or incomplete UV chart", [] {
    Mesh mesh;
    mesh.positions = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}};
    mesh.face_offsets = {0, 3};
    mesh.corner_verts = {0, 1, 2};
    mesh.face_material = {1};
    mesh.uvs = {{0, 0}, {1, 0}, {0, 1}};
    MeshRenderer renderer;
    renderer.materials.resize(1);
    CHECK(!valid_blockout_surface(&mesh, &renderer));
    renderer.materials.push_back(std::make_shared<Material>());
    CHECK(valid_blockout_surface(&mesh, &renderer));
    mesh.uvs.pop_back();
    CHECK(!valid_blockout_surface(&mesh, &renderer));
  });

  test("Promoting an inline material preserves ownership while variants receive new identities", [] {
    Material m;
    m.name = "Brick";
    const auto dir = fs::join(scratch_project(), "Assets/R1268");
    auto promoted = create_material_asset(m, fs::join(dir, "Brick.mat"), true);
    CHECK(promoted && promoted->live_link_token() == m.live_link_token());
    if (!promoted) return;
    auto variant = create_material_asset(*promoted, fs::join(dir, "Variant.mat"));
    CHECK(variant && !variant->live_link_token().empty() && variant->live_link_token() != m.live_link_token());
    auto sibling = create_material_asset(m, fs::join(dir, "Sibling.mat"));
    CHECK(sibling && !sibling->live_link_token().empty() && sibling->live_link_token() != m.live_link_token());
  });
}
