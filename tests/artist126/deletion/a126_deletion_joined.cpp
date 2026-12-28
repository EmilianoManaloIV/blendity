// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/deletion/a126_deletion_catalog.h"

// The isolated deletion worktree has no assets producer. The Hub build must run this named test.
#if __has_include("../../../src/editor/artist126/assets/a126_assets_retention.h")
#  include "../../../src/editor/artist126/assets/a126_assets_retention.h"
void test_a126_deletion_joined()
{
  test("Recovery: removing stairs keeps the hall texture and retries an interrupted move", [] {
    using namespace bl::artist126::deletion;
    namespace assets = bl::artist126::assets;
    assets::Catalog catalog("p", "unity", "main");
    const Key stairs{"p", "main", "room", "unity", "stairs"};
    assets::Asset oak{"tex1", "oak", "guid1", "Blendity/Textures/Color/Oak.png", "bytes1",
                      4, assets::Kind::TextureColor, {{"hall", "door"}, {"room", "stairs"}}, {}, 0};
    CHECK(catalog.put(oak));
    SourceLedger source;
    const std::vector<Part> parts{{"stairs", PartKind::object, stairs, {}, "tex1"}};
    std::string checkpoint, saved;
    const auto persist = [&](std::string_view bytes, const Retirement &, const assets::Catalog &next) {
      checkpoint.assign(bytes);
      return next.save(saved);
    };
    CHECK(apply_with_catalog(source, stairs, 44, SourceOp::remove, {true, true, true},
                             parts, catalog, persist) == Result::applied);
    assets::Catalog reopened("p", "unity", "main");
    CHECK(reopened.load(saved));
    CHECK(source.load(checkpoint));
    CHECK(!source.allows_work(stairs, 43, true));
    const auto *shared = reopened.find("tex1");
    CHECK(shared && shared->users.size() == 1 && shared->users.count({"hall", "door"}));
    int attempts = 0;
    auto sweep = [&](bool complete, bool succeed) {
      assets::cleanup(reopened, {"p", "unity", "main", 42, complete}, 42, 1000,
                      [](const assets::Asset &a) {
                        return assets::Evidence{a.engineId, a.fingerprint, true, true, false, false};
                      },
                      [&](const assets::Asset &, const assets::Catalog &) {
                        ++attempts;
                        return succeed;
                      });
    };
    sweep(true, true);
    CHECK(attempts == 0);
    CHECK(reopened.release("tex1", {"hall", "door"}));
    sweep(false, true);
    CHECK(attempts == 0);
    sweep(true, false);
    const auto *original = reopened.find("tex1");
    CHECK(attempts == 1 && original && original->path == oak.path && !original->recoveredAt);
    sweep(true, true);
    sweep(true, true);
    const auto *recovered = reopened.find("tex1");
    CHECK(attempts == 2 && recovered && recovered->recoveredAt == 1000 &&
          recovered->engineId == oak.engineId && recovered->originalPath == oak.path);
    const assets::Sync receipt{"p", "unity", "main", 42, true};
    const auto proof = [](const assets::Asset &a) {
      return assets::Evidence{a.engineId, a.fingerprint, true, true, false, false};
    };
    const auto publish = [](const assets::Asset &, const assets::Catalog &) { return true; };
    const auto early = assets::expire(reopened, receipt, 42, 1000 + 7 * 86400 - 1, "7", proof, publish);
    CHECK(early.admitted && !early.expired && reopened.find("tex1"));
    CHECK(assets::restore(reopened, receipt, 42, "tex1", proof, publish) ==
          assets::RestoreResult::Restored);
    CHECK(apply_with_catalog(source, stairs, 45, SourceOp::restore, {true, true, true},
                             parts, reopened, persist) == Result::applied);
    const auto *restored = reopened.find("tex1");
    CHECK(restored && restored->path == oak.path && restored->users.count({"room", "stairs"}));
  });
}
#else
void test_a126_deletion_joined()
{
  std::puts("[skip] Recovery shared catalog drill needs the joined assets worktree");
}
#endif
