// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "editor/artist126/assets/a126_assets_catalog.h"

namespace {
using namespace bl::artist126::assets;

const User hall{"hall", "door"};
const User room{"room", "stairs"};

Asset oak() {
  return {"oak-01", "oak", "guid1", "Blendity/Textures/Color/Oak.png", "bytes1", 4,
          Kind::TextureColor, {hall, room}, {}, 0};
}

void shared_texture_rename() {
  Catalog catalog("project", "unity", "mainBranch");
  auto texture = oak();
  CHECK(catalog.put(texture));
  texture.path = "Blendity/Textures/Color/Dark Oak.png";
  texture.revision = 5;
  texture.users.clear();
  CHECK(catalog.put(texture));
  const auto *stored = catalog.find(texture.id);
  CHECK(stored && stored->engineId == "guid1" && stored->origin == "oak" && stored->path == texture.path);
  CHECK(stored && stored->users.count(hall) == 1 && stored->users.count(room) == 1);
  CHECK(catalog.release(texture.id, room));
  CHECK(!catalog.release(texture.id, room));
  CHECK(!catalog.release("unknown", hall));
  CHECK(catalog.put(texture));
  CHECK(stored && stored->users.size() == 1 && stored->users.count(hall) == 1);
  CHECK(!catalog.put(oak()));
  texture.fingerprint = "conflict";
  CHECK(!catalog.put(texture));
  CHECK(stored && stored->revision == 5 && stored->fingerprint == "bytes1");
}

void reject_duplicate_or_unsafe_paths() {
  Catalog catalog("project", "godot", "mainBranch");
  CHECK(catalog.put(oak()));
  auto other = oak();
  other.id = "pine-01";
  other.path = "Blendity/Textures/Color/Pine.png";
  CHECK(!catalog.put(other));  // Native ID already owned by oak.
  other.engineId = "guid2";
  for (const char *path : {"blendity/textures/Color/OAK.png", "Blendity/Textures/Color/Oak.png/extra",
                           "Blendity/Textures/Color", "../Oak.png", "Blendity//Oak.png", "Blendity/",
                           "Blendity/./Oak.png", "Blendity/../Oak.png", "C:/Oak.png", "/Oak.png",
                           "Blendity\\Oak.png", "Blendity/Oak.png:stream", "Blendity/NUL.png",
                           "Blendity/Oak.png.", "Blendity/.git/file", "Blendity/OAK~1.PNG"}) {
    other.path = path;
    CHECK(!catalog.put(other));
  }
  other.path = "Blendity/Textures/Color/Pine.png";
  CHECK(catalog.put(other));
  CHECK(catalog.entries().size() == 2);
}

void catalog_snapshot_round_trip() {
  Catalog catalog("project", "blender", "mainBranch");
  CHECK(catalog.put(oak()));
  std::string bytes;
  CHECK(catalog.save(bytes));
  CHECK(bytes == "BLASSET\t1\tproject\tblender\tmainBranch\t1\n"
                 "A\toak-01\toak\tguid1\tBlendity/Textures/Color/Oak.png\tbytes1\t4\t2\t\t0\t2\n"
                 "U\thall\tdoor\nU\troom\tstairs\nC\t8188591612853732928\n");
  Catalog reopened("project", "blender", "mainBranch");
  CHECK(reopened.load(bytes));
  std::string after;
  CHECK(reopened.save(after) && after == bytes);
  CHECK(!reopened.load(bytes.substr(0, bytes.size() - 1)));
  CHECK(!reopened.load(bytes + "junk\n"));
  auto altered = bytes;
  const auto revision = altered.find("\t4\t2\t");
  CHECK(revision != altered.npos);
  if (revision != altered.npos) {
    altered[revision + 1] = '5';
    CHECK(!reopened.load(altered));
  }
  CHECK(!reopened.load("BLASSET\t2\tproject\tblender\tmainBranch\t0\n"));
  CHECK(!reopened.load("BLASSET\t1\tother\tblender\tmainBranch\t0\n"));
  CHECK(!reopened.load("BLASSET\t1\tproject\tunity\tmainBranch\t0\n"));
  CHECK(!reopened.load("BLASSET\t1\tproject\tblender\totherBranch\t0\n"));
  CHECK(!reopened.load("BLASSET\t1\tproject\tblender\tmainBranch\t18446744073709551616\n"));
  CHECK(!reopened.load("BLASSET\t1\tproject\tblender\tmainBranch\t2\n" +
                       bytes.substr(bytes.find('\n') + 1) + bytes.substr(bytes.find('\n') + 1)));
  CHECK(reopened.save(after) && after == bytes);
}

void catalog_recovery_state_round_trip() {
  Catalog catalog("project", "unreal", "mainBranch");
  auto texture = oak();
  CHECK(catalog.put(texture));
  CHECK(!catalog.relocate(texture, "oak-01/Oak.png", 100));
  CHECK(catalog.release(texture.id, hall));
  CHECK(catalog.release(texture.id, room));
  CHECK(!catalog.relocate(texture, "oak-01/Oak.png", 100));  // Stale reference snapshot.
  texture.users.clear();
  CHECK(catalog.relocate(texture, "oak-01/Oak.png", 100));
  std::string snapshot;
  CHECK(catalog.save(snapshot));
  Catalog reopened("project", "unreal", "mainBranch");
  CHECK(reopened.load(snapshot));
  const auto stamp = snapshot.find("\t100\t");
  CHECK(stamp != snapshot.npos);
  if (stamp != snapshot.npos) {
    snapshot[stamp + 1] = '2';
    CHECK(!reopened.load(snapshot));
  }
  const auto *stored = reopened.find(texture.id);
  CHECK(stored && stored->recoveredAt == 100 && stored->originalPath == texture.path && stored->engineId == "guid1");
  if (!stored) return;
  const auto recovered = *stored;
  CHECK(!reopened.relocate(recovered, "new.png", 0));
  CHECK(reopened.add(texture.id, hall));
  CHECK(!reopened.erase_recovered(recovered));
  CHECK(!reopened.erase_recovered(*stored));
  CHECK(reopened.relocate(*stored, texture.path, 0));
  CHECK(stored->path == texture.path && stored->recoveredAt == 0 && stored->originalPath.empty());
  CHECK(stored->users.count(hall) == 1);
}
}  // namespace

void test_asset_catalog() {
  test("artist126 shared texture keeps scene users after a rename", shared_texture_rename);
  test("artist126 catalog rejects duplicate native IDs and unsafe path aliases", reject_duplicate_or_unsafe_paths);
  test("artist126 catalog reload preserves its previous data after malformed or mismatched input", catalog_snapshot_round_trip);
  test("artist126 recovered asset preserves native identity and original path through restart", catalog_recovery_state_round_trip);
}

void test_asset_layout();
void test_asset_cleanup();
void test_a126_assets() {
  test_asset_catalog();
  test_asset_layout();
  test_asset_cleanup();
}
