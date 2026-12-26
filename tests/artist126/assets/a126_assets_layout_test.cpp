// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/assets/a126_assets_layout.h"

using namespace bl::artist126::assets;

namespace {

Asset asset(std::string id, Kind kind, std::string path) {
  Asset entry;
  entry.id = id;
  entry.origin = "source_" + id;
  entry.engineId = "engine_" + id;
  entry.path = std::move(path);
  entry.fingerprint = "bytes_" + id;
  entry.revision = 7;
  entry.kind = kind;
  return entry;
}

struct NativeFile {
  std::string bytes, metadata;
};

struct MigrationFixture {
  Catalog catalog{"project", "receiver", "main"};
  std::map<std::string, NativeFile> files;
  std::string persisted;
  std::size_t attempts = 0;
  std::size_t declineOn = 0;

  void add(const Asset &entry) {
    CHECK(catalog.put(entry));
    files.emplace(entry.path, NativeFile{entry.fingerprint, entry.engineId});
  }

  std::vector<LayoutEntry> inventory() const {
    std::vector<LayoutEntry> entries;
    for (const auto &file : files) entries.push_back({file.first});
    return entries;
  }

  bool commit(const Asset &before, const Catalog &staged) {
    if (++attempts == declineOn) return false;
    const auto file = files.find(before.path);
    const auto next = staged.find(before.id);
    std::string bytes;
    if (file == files.end() || file->second.bytes != before.fingerprint ||
        file->second.metadata != before.engineId || !next || !staged.save(bytes)) return false;
    if (!files.emplace(next->path, file->second).second) return false;
    files.erase(file);
    persisted = std::move(bytes);
    return true;
  }

  LayoutResult apply(const LayoutPreview &preview, const CancelLayout &cancel = {}) {
    return apply_layout(catalog, inventory(), preview,
                        [this](const Asset &before, const Catalog &staged) { return commit(before, staged); },
                        cancel);
  }
};

}  // namespace

void test_asset_layout() {
  test("Asset folder migration keeps native identity and shared links on repeated dry runs", [] {
    MigrationFixture fixture;
    fixture.add(asset("a", Kind::TextureColor, "Old/Oak.png"));
    fixture.add(asset("b", Kind::TextureColor, "Legacy/oak.png"));
    fixture.add(asset("script", Kind::Script, "Legacy/Runner.cs"));
    fixture.add(asset("stay", Kind::TextureColor, "blendity/Textures/Color/cedar.png"));
    fixture.files.emplace("blendity/Textures/Color/OAK.PNG", NativeFile{"unmanaged", "local"});
    CHECK(fixture.catalog.add("a", {"room", "stairs"}));
    CHECK(fixture.catalog.add("a", {"hall", "door"}));

    auto occupied = fixture.inventory();
    LayoutPreview preview, repeat;
    CHECK(preview_layout(fixture.catalog, occupied, preview));
    std::reverse(occupied.begin(), occupied.end());
    CHECK(preview_layout(fixture.catalog, occupied, repeat));
    CHECK(preview.moves().size() == 2 && repeat.moves().size() == 2);
    if (preview.moves().size() != 2 || repeat.moves().size() != 2) return;
    CHECK(preview.moves()[0].path == "blendity/Textures/Color/Oak_2.png");
    CHECK(preview.moves()[1].path == "blendity/Textures/Color/oak_3.png");
    CHECK(preview.moves()[0].path == repeat.moves()[0].path);
    CHECK(preview.moves()[1].path == repeat.moves()[1].path);
    CHECK(fixture.attempts == 0 && fixture.files.count("Old/Oak.png") == 1);

    const LayoutResult result = fixture.apply(preview);
    CHECK(result.status == LayoutStatus::Complete && result.moved == 2);
    CHECK(fixture.files.size() == 5 && fixture.files.count("Legacy/Runner.cs") == 1);
    CHECK(fixture.files.at("blendity/Textures/Color/OAK.PNG").bytes == "unmanaged");
    CHECK(fixture.files.at("blendity/Textures/Color/Oak_2.png").metadata == "engine_a");
    CHECK(fixture.files.at("blendity/Textures/Color/Oak_2.png").bytes == "bytes_a");
    Catalog reopened{"project", "receiver", "main"};
    CHECK(reopened.load(fixture.persisted));
    const Asset *saved = reopened.find("a");
    CHECK(saved && saved->engineId == "engine_a" && saved->revision == 7 &&
          saved->users.count({"room", "stairs"}) && saved->users.count({"hall", "door"}));

    CHECK(fixture.apply(preview).status == LayoutStatus::Stale);
    CHECK(preview_layout(reopened, fixture.inventory(), repeat) && repeat.moves().empty());
    CHECK(fixture.apply(repeat).status == LayoutStatus::Complete && fixture.attempts == 2);
  });

  test("Asset folder migration assigns each managed type to its content folder", [] {
    MigrationFixture fixture;
    const std::pair<Kind, const char *> folders[] = {
        {Kind::Mesh, "Meshes"}, {Kind::Material, "Materials"}, {Kind::TextureColor, "Textures/Color"},
        {Kind::TextureNormal, "Textures/Normals"}, {Kind::TextureMask, "Textures/Masks"},
        {Kind::LightTexture, "Lighting/Light Textures"}, {Kind::ReflectionProbe, "Lighting/Reflection Probes"},
        {Kind::LightVolume, "Lighting/Light Volumes"}, {Kind::Collider, "Colliders"},
        {Kind::Animation, "Animations"}, {Kind::Scene, "Scenes"}, {Kind::Other, "Other"},
    };
    for (const auto &folder : folders) {
      const auto id = std::to_string(static_cast<int>(folder.first));
      fixture.add(asset(id, folder.first, "Legacy/" + id + ".asset"));
    }
    auto recovery = asset("retired", Kind::Mesh, "Legacy/retired.asset");
    CHECK(fixture.catalog.put(recovery));
    CHECK(fixture.catalog.relocate(recovery, "Old/retired.asset", 1));

    LayoutPreview preview;
    CHECK(preview_layout(fixture.catalog, fixture.inventory(), preview));
    const LayoutResult result = fixture.apply(preview);
    CHECK(result.status == LayoutStatus::Complete && result.moved == std::size(folders));
    for (const auto &folder : folders) {
      const auto id = std::to_string(static_cast<int>(folder.first));
      CHECK(fixture.files.count(std::string("Blendity/") + folder.second + "/" + id + ".asset") == 1);
    }
    CHECK(fixture.catalog.find("retired") && fixture.catalog.find("retired")->recoveredAt == 1);
  });

  test("Asset folder migration preserves the extension of long occupied filenames", [] {
    MigrationFixture fixture;
    const std::string stem(251, 'x');
    fixture.add(asset("long", Kind::Mesh, "Legacy/" + stem + ".obj"));
    fixture.files.emplace("Blendity/Meshes/" + stem + ".obj", NativeFile{"unmanaged", "local"});
    LayoutPreview preview;
    CHECK(preview_layout(fixture.catalog, fixture.inventory(), preview));
    CHECK(preview.moves().size() == 1);
    if (preview.moves().size() == 1) {
      CHECK(preview.moves()[0].path == "Blendity/Meshes/" + stem.substr(2) + "_2.obj");
    }
  });

  test("Asset folder migration accepts unmanaged native names and guards unsafe paths", [] {
    MigrationFixture fixture;
    fixture.add(asset("color", Kind::TextureColor, "Legacy/Wall.png"));
    fixture.files.emplace(u8"Art/Caf\u00e9.png", NativeFile{"local pixels", "local metadata"});
    fixture.files.emplace(u8"Blendity/Textures/Color/Caf\u00e9.png", NativeFile{"other", "metadata"});
    fixture.files.emplace("Blendity/Textures/Color/WALL.png", NativeFile{"occupied", "metadata"});
    std::string longPath = "Art/";
    for (int i = 0; i < 5; ++i) longPath += std::string(210, 'x') + "/";
    longPath += "Oak.png";
    for (const auto &path : {"Art/Oak~backup.png", "Samples~/Example.png", ".git/config"}) {
      fixture.files.emplace(path, NativeFile{"unmanaged", "metadata"});
    }
    fixture.files.emplace(longPath, NativeFile{"unmanaged", "metadata"});
    LayoutPreview preview;
    CHECK(preview_layout(fixture.catalog, fixture.inventory(), preview));
    CHECK(preview.moves().size() == 1);
    if (preview.moves().size() != 1) return;
    CHECK(preview.moves()[0].path == "Blendity/Textures/Color/Wall_2.png");
    const LayoutResult result = fixture.apply(preview);
    CHECK(result.status == LayoutStatus::Complete && result.moved == 1);
    CHECK(fixture.files.at(u8"Art/Caf\u00e9.png").bytes == "local pixels");
    CHECK(!fixture.catalog.put(asset("utf8", Kind::TextureColor, u8"Art/Caf\u00e9.png")));

    CHECK(fixture.files.count("Art/Oak~backup.png") && fixture.files.count("Samples~/Example.png") &&
          fixture.files.count(".git/config") && fixture.files.count(longPath));
    for (const auto &invalid : {u8"../Caf\u00e9.png", "Art/../Wall.png", "Art/./Wall.png",
                                "/Art/Wall.png", "Art//Wall.png", "Art/Wall.png/",
                                "C:/Wall.png", "Art/Wall:other.png", "Art\\Wall.png", "Art/Wall\n.png"}) {
      auto occupied = fixture.inventory();
      occupied.push_back({invalid});
      CHECK(!preview_layout(fixture.catalog, occupied, preview));
    }
  });

  test("Asset folder migration rejects stale collision choices, changed references and missing inputs", [] {
    MigrationFixture fixture;
    fixture.add(asset("mesh", Kind::Mesh, "Legacy/Wall.asset"));
    LayoutPreview preview;
    CHECK(preview_layout(fixture.catalog, fixture.inventory(), preview));
    const auto occupied = fixture.inventory();
    Catalog otherBranch = Catalog{"project", "receiver", "older"};
    CHECK(otherBranch.put(*fixture.catalog.find("mesh")));
    CHECK(apply_layout(otherBranch, occupied, preview, {}).status == LayoutStatus::Stale);

    fixture.files.emplace("Blendity/Meshes/wall.asset", NativeFile{"local", "asset"});
    CHECK(fixture.apply(preview).status == LayoutStatus::Stale && fixture.attempts == 0);
    CHECK(preview_layout(fixture.catalog, fixture.inventory(), preview));
    CHECK(fixture.catalog.add("mesh", {"room", "wall"}));
    CHECK(fixture.apply(preview).status == LayoutStatus::Stale && fixture.attempts == 0);
    CHECK(!preview_layout(fixture.catalog, {{"Blendity/Meshes/wall.asset"}}, preview));
    CHECK(fixture.apply(preview).status == LayoutStatus::Stale && fixture.attempts == 0);

    const std::vector<LayoutEntry> blocked = {{"Legacy/Wall.asset"}, {"Blendity/Meshes"}};
    CHECK(!preview_layout(fixture.catalog, blocked, preview));
    CHECK(fixture.files.count("Legacy/Wall.asset") == 1);
  });

  test("Asset folder migration preserves usable files across cancellation and an interrupted transaction", [] {
    MigrationFixture fixture;
    for (const std::string id : {"a", "b", "c"}) fixture.add(asset(id, Kind::Mesh, "Legacy/" + id + ".asset"));
    LayoutPreview preview;
    CHECK(preview_layout(fixture.catalog, fixture.inventory(), preview));
    const LayoutResult cancelled = fixture.apply(preview, [&] { return fixture.attempts == 1; });
    CHECK(cancelled.status == LayoutStatus::Cancelled && cancelled.moved == 1);
    CHECK(fixture.files.count("Blendity/Meshes/a.asset") == 1 && fixture.files.count("Legacy/b.asset") == 1);

    CHECK(preview_layout(fixture.catalog, fixture.inventory(), preview));
    fixture.declineOn = 3;
    const LayoutResult interrupted = fixture.apply(preview);
    CHECK(interrupted.status == LayoutStatus::Declined && interrupted.moved == 1);
    CHECK(fixture.files.count("Blendity/Meshes/b.asset") == 1 && fixture.files.count("Legacy/c.asset") == 1);
    Catalog reopened{"project", "receiver", "main"};
    CHECK(reopened.load(fixture.persisted));
    const Asset *staged = reopened.find("c");
    CHECK(staged && staged->path == "Legacy/c.asset");
    CHECK(preview_layout(reopened, fixture.inventory(), preview) && preview.moves().size() == 1);
    const LayoutResult resumed = fixture.apply(preview);
    CHECK(resumed.status == LayoutStatus::Complete && resumed.moved == 1);
    CHECK(fixture.files.count("Blendity/Meshes/c.asset") == 1 && fixture.files.size() == 3);
  });
}
