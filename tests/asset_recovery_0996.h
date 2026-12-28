// SPDX-License-Identifier: GPL-2.0-or-later
// Included by test_assets.cpp after the isolated project and Unity fixture helpers.
static void tests_asset_recovery_0996() {
  test("0996 malformed numeric fields leave a native material unchanged and a repair still loads", [] {
    Material m;
    m.roughness = 0.25f;
    m.metallic = 0.5f;
    const auto version = m.version;
    for (const char *bad : {"Roughness junk", "Roughness 0.2x", "Roughness 1e999", "Roughness NaN", "Roughness Inf",
                            "Roughness", "Base_Color 1 0 junk", "Base_Color 0 1", "Surface_Type 1x",
                            "Surface_Type 999999999999", "Double_Sided no", "Base_Map tex.png bad"}) {
      CHECK(!load_material_text(std::string("blendity_material 1\nMetallic 0.95\n") + bad + "\n", m));
      CHECK(m.version == version && m.roughness == 0.25f && m.metallic == 0.5f);
    }
    CHECK(load_material_text("blendity_material 1\nRoughness 7.5e-1\nUnknown tag\n", m));
    CHECK(m.roughness == 0.75f && m.metallic == 0.5f);
  });

  test("0996 scene fallback cannot overwrite malformed or restored files, Refresh adopts repairs in place", [] {
    r594::Project project("r996-fallback");
    Editor ed;
    ed.init_headless(800, 600);
    const std::string path = "Assets/Repaired.mat", file = resolve_asset_path(path);
    Scene source;
    auto original = make_material("Repaired", Vec3(0.5f));
    original->asset_path = path;
    original->roughness = 0.25f;
    source.create("Receiver")->add<MeshRenderer>()->materials = {original, original};
    const std::string scene = save_scene_text(source);
    CHECK(fs::write_file(file, "unknown material format"));
    std::string error, disk;
    Scene opened;
    CHECK(load_scene_text(scene, opened, error));
    relink_material_assets(opened, false);
    auto m = material_asset(path);
    CHECK(m && m->roughness == 0.25f);
    if (!m) return;
    save_dirty_material_assets();
    CHECK(fs::read_file(file, disk) && disk == "unknown material format");
    for (const char *incomplete : {"blendity_material 1\n", "blendity_material 1\nunknown junk\n",
                                   "blendity_material 1\nRoughness junk\n", "blendity_material 2\n  Name Future\n"}) {
      CHECK(fs::write_file(file, incomplete));
      CHECK(ed.run_action_for_test("assets.refresh"));
      save_dirty_material_assets();
      CHECK(m->roughness == 0.25f && fs::read_file(file, disk) && disk == incomplete);
    }
    Material recovered;
    recovered.roughness = 0.75f;
    const std::string repaired = save_material_text(recovered);
    CHECK(fs::write_file(file, repaired));
    save_dirty_material_assets();
    CHECK(fs::read_file(file, disk) && disk == repaired);
    CHECK(ed.run_action_for_test("assets.refresh"));
    CHECK(m == material_asset(path) && m->roughness == 0.75f);
    const uint64_t version = m->version;
    CHECK(ed.run_action_for_test("assets.refresh") && m->version == version);
    Scene reopened;
    CHECK(load_scene_text(scene, reopened, error));
    relink_material_assets(reopened, false);
    auto *obj = reopened.find_by_name("Receiver");
    auto *mr = obj ? obj->get<MeshRenderer>() : nullptr;
    CHECK(mr && mr->materials.size() == 2 && mr->materials[0] == m && mr->materials[1] == m);
    m->roughness = 0.5f;
    m->touch();
    recovered.roughness = 0.125f;
    const std::string external = save_material_text(recovered);
    CHECK(fs::write_file(file, external));
    CHECK(ed.run_action_for_test("assets.refresh"));
    save_dirty_material_assets();
    CHECK(m->roughness == 0.5f && fs::read_file(file, disk) && disk == external);
    CHECK(fs::write_file(file, repaired));
    save_dirty_material_assets();
    CHECK(fs::read_file(file, disk) && load_material_text(disk, recovered) && recovered.roughness == 0.5f);
  });

  test("0996 missing material recovery preserves deliberate edits even if the file reappears", [] {
    r594::Project project("r996-missing");
    Editor ed;
    ed.init_headless(800, 600);
    auto first = make_material("First", Vec3(0.5f)), second = make_material("Second", Vec3(1.0f));
    first->asset_path = "Assets/First.mat";
    second->asset_path = "Assets/Second.mat";
    ed.scene().create("Fallback")->add<MeshRenderer>()->materials = {first, second};
    relink_material_assets(ed.scene(), false);
    second->roughness = 0.125f;
    second->touch();
    // Native reconstruction persists First's ID. The returning Second file carries only the values.
    const auto original_id = first->live_link_id;
    const auto reconstructed = save_material_text(*first, true);
    const auto replacement = save_material_text(*first);
    CHECK(reconstructed != replacement);
    CHECK(fs::write_file(resolve_asset_path(second->asset_path), replacement));
    CHECK(ed.run_action_for_test("assets.refresh"));
    save_dirty_material_assets();
    std::string disk;
    CHECK(fs::read_file(resolve_asset_path(first->asset_path), disk) && disk == reconstructed);
    Material restored;
    CHECK(load_material_text(disk, restored) && restored.live_link_id_persisted && restored.live_link_id == original_id);
    CHECK(second->roughness == 0.125f && fs::read_file(resolve_asset_path(second->asset_path), disk) && disk == replacement);
  });

  test("0996 prefab instances share a refreshed native material without rewriting the prefab", [] {
    r594::Project project("r996-prefab");
    Editor ed;
    ed.init_headless(800, 600);
    const std::string dir = "Assets/Imported/R996/", path = dir + "Shelf.mat", prefab = dir + "Shelf.prefab";
    const std::string yaml = "%YAML 1.1\n--- !u!1 &1\nGameObject:\n  m_Name: Shelf\n--- !u!4 &4\nTransform:\n"
                             "  m_GameObject: {fileID: 1}\n  m_Father: {fileID: 0}\n--- !u!33 &33\nMeshFilter:\n"
                             "  m_GameObject: {fileID: 1}\n  m_Mesh: {fileID: 10202, guid: 0000000000000000e000000000000000, type: 0}\n"
                             "--- !u!23 &2300\nMeshRenderer:\n  m_GameObject: {fileID: 1}\n  m_Materials:\n  - " + r395::mat_ref(5) + "\n";
    Material src;
    src.roughness = 0.25f;
    auto m = create_material_asset(src, path);
    CHECK(m);
    if (!m) return;
    CHECK(fs::write_file(resolve_asset_path(prefab), yaml));
    CHECK(fs::write_file(resolve_asset_path(dir + ".unity-guids"), "cccc0000cccc0000cccc0000cccc0005\tAssets/Shelf.mat\t" + path + "\n"));
    ed.command("import " + prefab);
    auto count = [&]() {
      size_t n = 0;
      ed.scene().for_each([&](GameObject &g) {
        if (auto *mr = g.get<MeshRenderer>()) for (const auto &slot : mr->materials) if (slot == m) ++n;
      });
      return n;
    };
    CHECK(count() == 1);
    src.roughness = 0.75f;
    CHECK(fs::write_file(resolve_asset_path(path), save_material_text(src)));
    CHECK(ed.run_action_for_test("assets.refresh"));
    ed.command("import " + prefab);
    CHECK(count() == 2 && m->roughness == 0.75f);
    std::string disk;
    CHECK(fs::read_file(resolve_asset_path(prefab), disk) && disk == yaml);
  });

  test("0996 ordinary FBX import leaves an unsupported existing material untouched", [] {
    r594::Project project("r996-fbx");
    Editor ed;
    ed.init_headless(800, 600);
    MeshPtr cube = primitives::cube();
    ExportItem item;
    item.name = "Creature";
    item.mesh = cube.get();
    item.materials = {make_material("Skin996", Vec3(1.0f))};
    const std::string model = fs::join(project.path, "creature.fbx");
    CHECK(fs::write_file(model, export_fbx({item}, ExportOptions{})));
    const std::string file = resolve_asset_path("Assets/Materials/creature/Skin996.mat");
    const std::string unsupported = "blendity_material 2\n  Name Future\n";
    // A folder without a matching source belongs to another model. Import would
    // intentionally choose "creature 2" and never read this unsupported file.
    CHECK(fs::make_dirs(fs::parent(file)));
    CHECK(fs::write_file(fs::join(fs::parent(file), ".import-source"), to_lower(fs::normalize(model)) + "\n"));
    CHECK(fs::write_file(file, unsupported));
    ed.command("import " + model);
    ed.step_frame_headless();
    bool local = false;
    ed.scene().for_each([&](GameObject &g) {
      if (auto *mr = g.get<MeshRenderer>()) for (const auto &m : mr->materials)
        if (m && m->name == "Skin996" && m->asset_path.empty()) local = true;
    });
    std::string disk;
    CHECK(local);
    CHECK(fs::read_file(file, disk) && disk == unsupported);
  });

  test("0996 folder rename follows toon maps and axis materials in loaded assets and Undo copies", [] {
    r594::Project project("r996-move");
    Editor ed;
    ed.init_headless(800, 600);
    CHECK(fs::make_dirs(resolve_asset_path("Assets/Old")));
    Material src;
    src.axis_mode = 1;
    src.axis_high = "Assets/Old/Stone.mat";
    src.axis_bottom = "Assets/Older/Snow.mat";
    src.lil.on = true;  // Only an enabled lilToon block is serialized (ADR 0100).
    src.lil.matcap_tex.path = "Assets\\Old\\Color.png";
    src.lil.emission_blend_mask.path = "Assets/Old/Noise.ptex#mask";
    auto m = create_material_asset(src, "Assets/Surface.mat");
    CHECK(m);
    if (!m) return;
    ed.command("select Cube");
    ed.command("assignmat Assets/Surface.mat 0");
    ed.step_frame_headless();
    CHECK(r485a::worn_by(ed, "Cube") == m);
    CHECK(!ed.scene().find_by_name("Cone"));
    ed.command("create Cone");
    ed.step_frame_headless();
    CHECK(ed.scene().find_by_name("Cone"));
    ed.command("renameasset Assets/Old New");
    auto check = [&]() {
      CHECK(m->axis_high == "Assets/New/Stone.mat" && m->axis_bottom == "Assets/Older/Snow.mat");
      CHECK(m->lil.matcap_tex.path == "Assets/New/Color.png" && m->lil.emission_blend_mask.path == "Assets/New/Noise.ptex#mask");
    };
    check();
    ed.command("undo");
    ed.step_frame_headless();
    CHECK(!ed.scene().find_by_name("Cone"));
    CHECK(r485a::worn_by(ed, "Cube") == m);
    check();
    std::string disk;
    Material saved;
    CHECK(fs::read_file(resolve_asset_path("Assets/Surface.mat"), disk) && load_material_text(disk, saved));
    CHECK(saved.axis_high == m->axis_high && saved.axis_bottom == m->axis_bottom);
    CHECK(saved.lil.on && saved.lil.matcap_tex.path == m->lil.matcap_tex.path);
    CHECK(saved.lil.emission_blend_mask.path == m->lil.emission_blend_mask.path);

    ed.command("create Cone");
    ed.step_frame_headless();
    CHECK(ed.scene().find_by_name("Cone"));
    ed.command("renameasset Assets/Surface.mat Updated");
    CHECK(m->asset_path == "Assets/Updated.mat");
    saved.roughness = 0.25f;
    const std::string edited = save_material_text(saved), path = resolve_asset_path("Assets/Updated.mat");
    CHECK(fs::write_file(path, edited));
    CHECK(ed.run_action_for_test("assets.refresh"));
    CHECK(m->roughness == 0.25f);
    ed.command("undo");
    ed.step_frame_headless();
    CHECK(!ed.scene().find_by_name("Cone"));
    CHECK(r485a::worn_by(ed, "Cube") == m);
    CHECK(m->roughness == 0.25f && fs::read_file(path, disk) && disk == edited);
  });
}
