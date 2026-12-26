// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/deletion/a126_deletion_catalog.h"
#include "../../../src/editor/artist126/deletion/a126_deletion_protected.h"

using namespace bl::artist126::deletion;

void test_a126_deletion_source();
void test_a126_deletion_protected();
void test_a126_deletion_policy();
void test_a126_deletion_joined();

namespace {

struct SharedMap {
  std::string display_path;
  std::set<std::pair<std::string, std::string>> users;
};

struct CatalogFixture {
  SharedMap map{"Imported/Oak.png", {{"hall", "door"}, {"room", "stairs"}}};

  const char *project() const { return "project"; }
  const char *branch() const { return "main"; }
  const char *destination() const { return "blender1"; }
  const SharedMap *find(std::string_view id) const { return id == "oak" ? &map : nullptr; }

  bool release(std::string_view id, const std::pair<std::string, std::string> &user)
  {
    return find(id) && map.users.erase(user) == 1;
  }

  bool add(std::string_view id, const std::pair<std::string, std::string> &user)
  {
    return find(id) && map.users.insert(user).second;
  }
};

void test_drills()
{
  test("Live Link recovers a two-scene deletion after interrupted publication", [] {
    const Key stairs{"project", "main", "room", "blender1", "stairs"};
    const Key door{"project", "main", "hall", "blender1", "door"};
    const Authority authority{true, true, true};
    const std::vector<Part> inventory{
      {"stairs-root", PartKind::object, stairs, "", "oak"},
      {"hall-door", PartKind::object, door, "", "oak"},
    };
    CatalogFixture catalog;
    SourceLedger source;
    DestinationLedger destination;
    std::string durable;
    bool may_commit = true;
    unsigned commits = 0;
    const auto native = [&](std::string_view checkpoint, const Retirement &, const CatalogFixture &) {
      if (!may_commit) return false;
      durable = checkpoint;
      ++commits;
      return true;
    };
    const auto apply = [&](const Key &key, uint64_t revision, SourceOp op, const auto &parts) {
      return apply_with_catalog(source, key, revision, op, authority, parts, catalog, native);
    };
    CHECK(apply(stairs, 43, SourceOp::live, inventory) == Result::applied);
    CHECK(apply(door, 7, SourceOp::live, inventory) == Result::applied);

    unsigned effects = 0;
    const DestinationCommit receive = [&](auto, const auto &) { ++effects; return true; };
    RemovalEvidence removal{stairs, 9, 43, true, false, false, true, true, true, true, true};
    CHECK(destination.observe_removal(stairs, removal, Policy::two_way, receive) == Result::rejected);
    CHECK(effects == 0);
    CHECK(catalog.map.users.size() == 2);

    auto duplicate = inventory;
    duplicate.push_back({"stairs-root", PartKind::object, door, "", "oak"});
    CHECK(apply(stairs, 44, SourceOp::remove, duplicate) == Result::rejected);
    auto missing_asset = inventory;
    missing_asset.front().asset = "untracked-map";
    CHECK(apply(stairs, 44, SourceOp::remove, missing_asset) == Result::commit_failed);
    CHECK(commits == 2);
    CHECK(catalog.map.users.size() == 2);
    CHECK(source.allows_work(stairs, 43, true));

    may_commit = false;
    CHECK(apply(stairs, 44, SourceOp::remove, inventory) == Result::commit_failed);
    CHECK(catalog.map.users.size() == 2);
    CHECK(source.load(durable));
    CHECK(source.allows_work(stairs, 43, true));

    catalog.map.display_path = "Renamed/Oak.png";
    may_commit = true;
    const Key other_engine{"project", "main", "room", "engine2", "stairs"};
    CHECK(apply(other_engine, 44, SourceOp::remove, inventory) == Result::rejected);
    CHECK(apply(stairs, 44, SourceOp::remove, inventory) == Result::applied);
    CHECK(catalog.map.users.size() == 1);
    CHECK(catalog.map.users.count({"hall", "door"}) == 1);
    CHECK(catalog.map.display_path == "Renamed/Oak.png");
    CHECK(source.load(durable));
    CHECK(source.allows_work(door, 7, true));
    CHECK(!source.allows_work(stairs, 43, true));
    CHECK(apply(stairs, 44, SourceOp::remove, inventory) == Result::stale);
    CHECK(commits == 3);

    CHECK(apply(stairs, 45, SourceOp::restore, inventory) == Result::applied);
    CHECK(catalog.map.users.size() == 2);
    CHECK(apply(stairs, 45, SourceOp::restore, inventory) == Result::stale);
    CHECK(commits == 4);
  });
}
}  // namespace

void test_a126_deletion()
{
  test_a126_deletion_source();
  test_a126_deletion_protected();
  test_a126_deletion_policy();
  test_drills();
  test_a126_deletion_joined();
}
