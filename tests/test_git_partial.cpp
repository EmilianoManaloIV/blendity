// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/scene/git_partial.h"

namespace {
namespace pg = bl::project_git;
using Op = pg::Operation;

struct PartialProject {
  std::filesystem::path root = std::filesystem::absolute(std::filesystem::u8path(test_dir())) /
                               ("git-partial-" + std::to_string(test_run_stamp()));
  std::string path = "Stair hall.scene";

  void put(const std::string &name, const std::string &bytes) const {
    std::ofstream out(root / name, std::ios::binary);
    out << bytes;
    out.close();
    CHECK(out.good());
  }
  std::string read(const std::string &name) const {
    std::ifstream in(root / name, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
  }
  pg::Request request(Op op, const std::string &name = {}) const {
    pg::Request q;
    q.root = root;
    q.editor_ready = true;
    if (op != Op::Init) q.snapshot = pg::execute(q).snapshot;
    q.operation = op;
    q.path = name;
    if (!name.empty()) q.paths = {name};
    if (op == Op::Commit) {
      q.message = "Stage selected scene data";
      q.author_name = "Fixture Artist";
      q.author_email = "fixture@example.invalid";
    }
    return q;
  }
  pg::Result staged(const std::string &name) const {
    auto q = request(Op::Diff, name);
    q.staged = true;
    return pg::execute(q);
  }
};
}  // namespace

void tests_git_partial() {
  test("A collider-only commit keeps saved lighting and unrelated staged and working files", [] {
    PartialProject p;
    std::filesystem::create_directories(p.root);
    CHECK(pg::execute(p.request(Op::Init)).ok);
    Scene scene;
    auto *stairs = scene.create("Stairs");
    auto *box = stairs->add<ColliderComponent>();
    auto *sun = scene.create("Sun")->add<Light>();
    const auto base = save_scene_text(scene, true);
    p.put(p.path, base);
    CHECK(pg::execute(p.request(Op::Stage, p.path)).ok);
    CHECK(pg::execute(p.request(Op::Commit)).ok);
    box->size.x = 4;
    const auto collider = save_scene_text(scene, true);
    sun->intensity = 7;
    const auto saved = save_scene_text(scene, true);
    p.put(p.path, saved);
    p.put("notes.txt", "reviewed\n");
    CHECK(pg::execute(p.request(Op::Stage, "notes.txt")).ok);
    p.put("notes.txt", "still editing\n");
    const auto q = p.request(Op::Stage, p.path);
    const std::vector<scene_git_diff::Change> rows{
        {stairs->id, ColliderComponent::kName, scene_git_diff::Kind::Modified, "Stairs", "Stairs"}};
    const auto before = p.read(".git/index");
    // Missing partial data must never fall through to a whole-file git add.
    auto incomplete = q;
    incomplete.partial_index = base;
    incomplete.partial_saved = saved;
    CHECK(!pg::execute(incomplete).ok);
    CHECK(p.read(".git/index") == before && p.read(p.path) == saved);
    CHECK(!git_partial::stage(q, base, saved, {}).ok);
    CHECK(!git_partial::stage(q, base, saved, {rows.front(), rows.front()}).ok);
    auto unsaved = q;
    unsaved.editor_ready = false;
    CHECK(!git_partial::stage(unsaved, base, saved, rows).ok);
    CHECK(p.read(".git/index") == before && p.read(p.path) == saved);
    // Use real reviewed bytes containing a metadata dependency, not a malformed file.
    stairs->name = "Landing";
    const auto renamed = save_scene_text(scene, true);
    p.put(p.path, renamed);
    auto renamed_rows = rows;
    renamed_rows.front().after_name = "Landing";
    const auto blocked = git_partial::stage(p.request(Op::Stage, p.path), base, renamed, renamed_rows);
    CHECK(!blocked.ok && blocked.error.find("dependencies") != std::string::npos);
    CHECK(p.read(".git/index") == before && p.read(p.path) == renamed);
    p.put(p.path, saved);
    auto failed = git_partial::stage(q, base, "unsupported", rows);
    CHECK(!failed.ok && failed.error.find("whole file") != std::string::npos);
    p.put(".git/index.lock", "busy");
    CHECK(!git_partial::stage(q, base, saved, rows).ok);
    CHECK(p.read(".git/index.lock") == "busy");
    std::filesystem::remove(p.root / ".git/index.lock");
    p.put(p.path, collider);
    CHECK(git_partial::stage(q, base, saved, rows).stale);
    CHECK(p.read(".git/index") == before);
    CHECK(p.read(p.path) == collider);
    p.put(p.path, saved);
    CHECK(git_partial::stage(p.request(Op::Stage, p.path), base, saved, rows).ok);
    CHECK(p.staged(p.path).incoming.bytes == collider);
    CHECK(!git_partial::stage(q, base, saved, rows).ok);
    CHECK(pg::execute(p.request(Op::Commit, p.path)).ok);
    const auto committed = p.staged(p.path);
    CHECK(committed.ok && committed.local.bytes == collider && committed.incoming.bytes == collider);
    const auto other = p.staged("notes.txt");
    CHECK(other.ok && !other.local.present && other.incoming.bytes == "reviewed\n");
    CHECK(p.read(p.path) == saved && p.read("notes.txt") == "still editing\n");
  });

  test("Staged modifiers reload in saved order even when selected backwards or inserted first", [] {
    using scene_git_diff::Kind;
    for (bool existing_array : {false, true}) {
      PartialProject p;
      std::filesystem::create_directories(p.root);
      CHECK(pg::execute(p.request(Op::Init)).ok);
      Scene scene;
      auto *mesh = scene.create("Stairs");
      mesh->add<MeshFilter>()->mesh = primitives::cube();
      auto *sun = scene.create("Sun")->add<Light>();
      if (existing_array) mesh->add<ArrayModifier>();
      const auto base = save_scene_text(scene, true);
      p.put(p.path, base);
      CHECK(pg::execute(p.request(Op::Stage, p.path)).ok);
      CHECK(pg::execute(p.request(Op::Commit)).ok);

      mesh->add<MirrorModifier>();
      if (existing_array) std::swap(mesh->components[1], mesh->components[2]);
      else mesh->add<ArrayModifier>();
      const auto expected = save_scene_text(scene, true);
      sun->intensity = 7;
      const auto saved = save_scene_text(scene, true);
      p.put(p.path, saved);
      std::vector<scene_git_diff::Change> rows;
      if (!existing_array)
        rows.push_back({mesh->id, ArrayModifier::kName, Kind::Added, "Stairs", "Stairs"});
      rows.push_back({mesh->id, MirrorModifier::kName, Kind::Added, "Stairs", "Stairs"});
      CHECK(git_partial::stage(p.request(Op::Stage, p.path), base, saved, rows).ok);
      const auto staged = p.staged(p.path);
      CHECK(staged.ok && staged.incoming.bytes == expected && p.read(p.path) == saved);
      Scene reloaded;
      std::string error;
      CHECK(load_scene_text(staged.incoming.bytes, reloaded, error));
      auto *object = reloaded.find(mesh->id);
      CHECK(object && object->components.size() == 3 &&
            object->components[1].get() == object->get<MirrorModifier>() &&
            object->components[2].get() == object->get<ArrayModifier>());
    }
  });
}
