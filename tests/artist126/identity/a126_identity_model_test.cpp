// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"

#include "../../../src/editor/artist126/identity/a126_identity.h"
#include "../../../src/scene/unity_scene.h"

namespace {
struct MaterialFiles {
  std::string folder = fs::join(test_dir(), Material::new_live_link_id());

  MaterialFiles() { fs::make_dirs(folder); }
  ~MaterialFiles() { forget_material_assets(folder); }

  std::string write(const std::string &name, const std::string &bytes) const {
    const auto path = fs::join(folder, name + ".mat");
    CHECK(fs::write_file(path, bytes));
    return path;
  }
};

MaterialPtr load_linked_fallback(const Material &material, bool persisted)
{
  Scene source;
  source.create("Painted")->add<MeshRenderer>()->materials = {std::make_shared<Material>(material)};
  Scene reopened;
  std::string error;
  const bool loaded = load_scene_text(save_scene_text(source, persisted), reopened, error);
  CHECK(loaded && reopened.roots.size() == 1);
  if (!loaded || reopened.roots.size() != 1) return nullptr;
  relink_material_assets(reopened, false);
  const auto *renderer = reopened.roots.front()->get<MeshRenderer>();
  CHECK(renderer && renderer->materials.size() == 1);
  if (!renderer || renderer->materials.size() != 1) return nullptr;
  return renderer->materials.front();
}
}  // namespace

void test_a126_identity_model()
{
  test("Live Link reopened scenes never recycle the greatest removed placement ID", [] {
    Scene scene;
    auto *original = scene.create("Original");
    const auto original_id = original->id;
    auto undo = scene.clone();
    auto *duplicate = scene.duplicate(original);
    const auto removed_id = duplicate->id;
    CHECK(removed_id > original_id);
    original->name = "Renamed";
    CHECK(original->id == original_id);
    scene.destroy(duplicate);
    const auto bytes = save_scene_text(scene, true);
    CHECK(bytes.find("owner_floor126 " + std::to_string(removed_id + 1)) != bytes.npos);

    Scene reopened;
    std::string error;
    CHECK(load_scene_text(bytes, reopened, error));
    CHECK(reopened.find(original_id) && reopened.find(original_id)->name == "Renamed");
    CHECK(reopened.create("New")->id > removed_id);
    undo->reserve_owner_floor(scene.next_id());
    CHECK(undo->create("After Undo")->id > removed_id);
    CHECK(!load_scene_text(bytes + "owner_floor126 1\n", reopened, error));
    CHECK(!load_scene_text("blendity_scene 1\nowner_floor126 9007199254740993\n", reopened, error));

    Scene exhausted;
    exhausted.reserve_owner_floor(9007199254740991ULL);
    auto *last = exhausted.create("Last wire owner");
    CHECK(last->id == 9007199254740991ULL);
    exhausted.destroy(last);
    CHECK(load_scene_text(save_scene_text(exhausted, true), reopened, error));
    CHECK(reopened.next_id() == 9007199254740992ULL);

    Scene legacy;
    CHECK(load_scene_text("blendity_scene 1\nscene Legacy\nobject 8 0 Cube 1\nend\n", legacy, error));
    CHECK(legacy.create("New")->id == 9);
  });

  test("Live Link material identity survives shared placements, Undo and native material text", [] {
    Scene scene;
    auto *original = scene.create("Painted");
    auto shared = make_material("Shared paint", Vec3(0.5f));
    original->add<MeshRenderer>()->materials = {shared, shared};
    const auto id = shared->live_link_id;
    CHECK(bl::artist126::identity::valid_token(id));
    CHECK(id != Material{}.live_link_id);

    auto *duplicate = scene.duplicate(original);
    CHECK(duplicate->get<MeshRenderer>()->materials.front() == shared);
    auto undo = scene.clone();
    auto *undo_object = undo->find(original->id);
    CHECK(undo_object && undo_object->get<MeshRenderer>()->materials.front()->live_link_id == id);

    Scene reopened;
    std::string error;
    CHECK(load_scene_text(save_scene_text(scene, true), reopened, error));
    auto *reopened_object = reopened.find(original->id);
    auto *reopened_copy = reopened.find(duplicate->id);
    CHECK(reopened_object && reopened_copy);
    if (!reopened_object || !reopened_copy) return;
    const auto *renderer = reopened_object->get<MeshRenderer>();
    const auto *copy_renderer = reopened_copy->get<MeshRenderer>();
    CHECK(renderer && copy_renderer && renderer->materials.size() == 2 && copy_renderer->materials.size() == 2);
    if (!renderer || !copy_renderer || renderer->materials.size() != 2 || copy_renderer->materials.size() != 2) return;
    CHECK(renderer->materials[0] && renderer->materials[0] == renderer->materials[1]);
    CHECK(renderer->materials[0] == copy_renderer->materials[0]);
    CHECK(renderer->materials[0] && renderer->materials[0]->live_link_id == id);

    Material reloaded;
    CHECK(load_material_text(save_material_text(*shared, true), reloaded));
    CHECK(reloaded.live_link_id == id);
    CHECK(!load_material_text(save_material_text(*shared, true) + "live_link_id126 bad/id\n", reloaded));
    CHECK(reloaded.live_link_id == id);

    Material independent = *shared;
    independent.renew_live_link_id();
    CHECK(independent.live_link_id != id);
    CHECK(save_material_text(independent) == save_material_text(*shared));
    const auto independent_id = independent.live_link_id;
    CHECK(load_material_text(save_material_text(*shared), independent));
    CHECK(independent.live_link_id == independent_id);
  });

  test("Live Link cold-cache native and foreign materials take only persisted scene fallback IDs", [] {
    MaterialFiles files;
    set_foreign_material_loader(load_unity_material, unity_material_text);
    const std::string foreign = "%YAML 1.1\n--- !u!21 &2100000\nMaterial:\n  m_Name: Paint\n"
        "  m_Shader: {fileID: 46, guid: 0000000000000000f000000000000000, type: 0}\n";
    for (bool is_foreign : {false, true}) {
      Material fallback;
      const auto raw = is_foreign ? foreign : save_material_text(fallback);
      fallback.asset_path = files.write(is_foreign ? "Unity" : "Native", raw);
      auto provisional = load_linked_fallback(fallback, false);
      CHECK(provisional && provisional->foreign == is_foreign);
      CHECK(provisional && !provisional->live_link_id_persisted);
      CHECK(provisional && provisional->live_link_id != fallback.live_link_id);

      auto restored = load_linked_fallback(fallback, true);
      CHECK(restored && restored == provisional && restored->live_link_id_persisted);
      CHECK(restored && restored->live_link_token() == fallback.live_link_id);

      Material different = fallback;
      different.renew_live_link_id();
      auto later = load_linked_fallback(different, true);
      CHECK(later && later->live_link_token() == fallback.live_link_id);

      Material cold;
      cold.asset_path = files.write(is_foreign ? "Cold Unity" : "Cold Native", raw);
      auto cold_reopened = load_linked_fallback(cold, true);
      CHECK(cold_reopened && cold_reopened->foreign == is_foreign);
      CHECK(cold_reopened && cold_reopened->live_link_id_persisted);
      CHECK(cold_reopened && cold_reopened->live_link_token() == cold.live_link_id);
      std::string unchanged;
      CHECK(fs::read_file(fallback.asset_path, unchanged) && unchanged == raw);
      CHECK(fs::read_file(cold.asset_path, unchanged) && unchanged == raw);
    }
  });

  test("Live Link fences copied material tokens across serial load, preload, and Refresh", [] {
    MaterialFiles files;
    Material original;
    const auto raw = save_material_text(original, true);
    const auto path = files.write("Original", raw);
    auto first = material_asset(path);
    CHECK(first && first->live_link_token() == original.live_link_id);
    const auto copy_path = files.write("Copy", raw);
    auto copy = material_asset(copy_path);
    CHECK(first && copy && first != copy);
    if (!first || !copy) return;
    CHECK(first->live_link_token().empty() && copy->live_link_token().empty());

    Scene source;
    source.create("First")->add<MeshRenderer>()->materials = {first, copy};
    const auto scene_bytes = save_scene_text(source, true);
    CHECK(scene_bytes.find("live_link_id126") == scene_bytes.npos);
    Scene reopened;
    std::string error;
    CHECK(load_scene_text(scene_bytes, reopened, error));
    relink_material_assets(reopened, false);
    if (reopened.roots.empty()) return;
    const auto &reopened_slots = reopened.roots.front()->get<MeshRenderer>()->materials;
    CHECK(reopened_slots == std::vector<MaterialPtr>({first, copy}));

    Material batch_material;
    std::vector<std::string> preload;
    for (int i = 0; i < 8; ++i) {
      Material value = batch_material;
      if (i >= 2) value.renew_live_link_id();
      preload.push_back(files.write("Preload-" + std::to_string(i), save_material_text(value, true)));
    }
    preload_material_assets(preload);
    auto preload_a = material_asset(preload[0]);
    auto preload_b = material_asset(preload[1]);
    CHECK(preload_a && preload_b && preload_a->live_link_token().empty() && preload_b->live_link_token().empty());

    Material distinct;
    const auto distinct_path = files.write("Refresh", save_material_text(distinct, true));
    auto refreshed = material_asset(distinct_path);
    CHECK(refreshed && refreshed->live_link_token() == distinct.live_link_id);
    files.write("Refresh", raw);
    refresh_native_material_assets([](const Material &, uint64_t) {});
    CHECK(refreshed && refreshed->live_link_id == original.live_link_id && refreshed->live_link_token().empty());
    std::string unchanged;
    CHECK(fs::read_file(copy_path, unchanged) && unchanged == raw);
  });

  test("Live Link opens distinct embedded materials with a copied token without linking the ambiguous ID", [] {
    Scene source;
    MaterialPtr a = std::make_shared<Material>();
    MaterialPtr b = std::make_shared<Material>();
    source.create("Painted")->add<MeshRenderer>()->materials = {a, b};
    auto bytes = save_scene_text(source, true);
    const auto second = bytes.find(b->live_link_id);
    CHECK(second != bytes.npos);
    if (second == bytes.npos) return;
    bytes.replace(second, b->live_link_id.size(), a->live_link_id);

    Scene reopened;
    std::string error;
    CHECK(load_scene_text(bytes, reopened, error));
    if (reopened.roots.empty()) return;
    const auto &slots = reopened.roots.front()->get<MeshRenderer>()->materials;
    CHECK(slots.size() == 2 && slots[0] && slots[1] && slots[0] != slots[1]);
    if (slots.size() != 2 || !slots[0] || !slots[1]) return;
    CHECK(slots[0]->live_link_token().empty() && slots[1]->live_link_token().empty());
    const auto rewritten = save_scene_text(reopened, true);
    CHECK(rewritten.find("live_link_id126") == rewritten.npos);
    CHECK(load_scene_text(rewritten, reopened, error));
  });

  test("Live Link fences inline and resolved file claims together after relink and Refresh", [] {
    MaterialFiles files;
    for (bool refresh : {false, true}) {
      auto inline_material = std::make_shared<Material>();
      auto file_fallback = std::make_shared<Material>();
      const std::string name = refresh ? "Refresh-Mixed" : "Relink-Mixed";
      Material &disk_material = refresh ? *file_fallback : *inline_material;
      file_fallback->asset_path = files.write(name, save_material_text(disk_material, true));

      Scene source;
      source.create("Painted")->add<MeshRenderer>()->materials = {
          inline_material, file_fallback, inline_material};
      Scene reopened;
      std::string error;
      CHECK(load_scene_text(save_scene_text(source, true), reopened, error));
      if (reopened.roots.empty()) continue;
      auto *renderer = reopened.roots.front()->get<MeshRenderer>();
      CHECK(renderer && renderer->materials.size() == 3);
      if (!renderer || renderer->materials.size() != 3) continue;
      relink_material_assets(reopened, false);
      const auto &local = renderer->materials[0];
      const auto &linked = renderer->materials[1];
      CHECK(local && linked && local != linked && local == renderer->materials[2]);
      if (!local || !linked) continue;

      if (refresh) {
        CHECK(!local->live_link_token().empty() && !linked->live_link_token().empty());
        files.write(name, save_material_text(*inline_material, true));
        refresh_native_material_assets([](const Material &, uint64_t) {});
        reconcile_live_link_material_ids(reopened);
      }
      CHECK(local->live_link_id == linked->live_link_id);
      CHECK(local->live_link_token().empty() && linked->live_link_token().empty());
    }
  });

  test("Optional collider settings default to Adaptive and preserve authored compound choices", [] {
    CHECK(ColliderComponent{}.collision_timing == 0);
    CHECK(CompoundColliderComponent{}.collision_timing == 0);
    CHECK(CompoundColliderComponent{}.stair_choice == 0);
    Scene scene;
    auto *object = scene.create("Stairs");
    CHECK(object->get<CompoundColliderComponent>() == nullptr);
    auto *compound = object->add<CompoundColliderComponent>();
    compound->collision_timing = 1;
    compound->stair_choice = 2;
    Scene reopened;
    std::string error;
    CHECK(load_scene_text(save_scene_text(scene), reopened, error));
    auto *loaded = reopened.find(object->id);
    const auto *settings = loaded ? loaded->get<CompoundColliderComponent>() : nullptr;
    CHECK(settings && settings->collision_timing == 1 && settings->stair_choice == 2);
  });
}
