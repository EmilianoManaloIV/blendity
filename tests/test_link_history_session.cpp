// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/editor/ll125/ll125_session.h"
#include <thread>
#include <chrono>
#include "../src/core/json.h"
#include "../src/core/link_history_path.h"
#include "../src/core/net_server.h"
#include "../src/editor/livelink.h"
#include "../src/editor/history_session.h"
#include "../src/scene/bake_revision.h"
#include "../src/scene/decal_state.h"
#include "../src/scene/reference_apply.h"
#include <array>
#include <cstdlib>
#include <cstring>

namespace {
std::string session_project() {
  const auto root = std::filesystem::absolute(std::filesystem::u8path(test_dir()) /
                                              ("session-" + std::to_string(test_run_stamp()))).u8string();
  CHECK(fs::make_dirs(root));
  return root;
}

// The 1563 receiver reassembles the wire chunks before acknowledging a bake.
struct RecoveryAtlas {
  std::unique_ptr<ll125::TransferQueue> receiver;
  uint64_t owner = 0, lighting = 0;
  std::vector<std::array<float, 5>> corners;
  size_t starts = 0, completed = 0;

  void save(Editor &ed, GameObject &wall, livelink::Link &link) {
    auto settings = r35_small(16, 4);
    settings.directional = settings.denoise = false;
    Lightmapper mapper;
    const auto object = r35_object(wall.id, wall.mesh_filter()->mesh, wall.world_matrix());
    auto data = r35_run(mapper, {object}, {}, Environment{}, settings);
    data.scene_key = ed.lightmap_scene_key_for_test();
    owner = wall.id;
    lighting = data.scene_key;
    const auto &mesh = object.mesh->render_mesh();
    CHECK(lighting && !mesh.indices.empty() && data.pages.size() == 1 && data.entries.size() == 1);
    const auto entry = data.entries.find(owner);
    const bool valid = entry != data.entries.end() && entry->second.hash == object.hash &&
                       entry->second.tri_uv.size() == mesh.indices.size();
    CHECK(valid);
    if (!valid) return;
    // Capture the saved surface before the live wall is reverted.
    for (size_t i = 0; i < mesh.indices.size(); ++i) {
      const auto p = mesh.positions[mesh.indices[i]];
      const auto uv = entry->second.tri_uv[i];
      corners.push_back({p.x, p.y, p.z, uv.x, uv.y});
    }
    link.saved_lighting(std::make_unique<LightingData>(std::move(data)), {}, 0);
  }

  bool matches_corners(const std::vector<uint8_t> &stream) const {
    if (corners.empty() || stream.size() != 28 * corners.size()) return false;
    for (size_t i = 0; i < corners.size(); ++i) {
      // Each little-endian record starts with the source vertex and loop indices.
      const auto *sample = stream.data() + 28 * i + 8;
      for (float expected : corners[i]) {
        const uint32_t bits = uint32_t(sample[0]) | (uint32_t(sample[1]) << 8) |
                              (uint32_t(sample[2]) << 16) | (uint32_t(sample[3]) << 24);
        float actual;
        std::memcpy(&actual, &bits, sizeof(actual));
        if (actual != expected) return false;
        sample += 4;
      }
    }
    return true;
  }

  bool check_body(const Json &body, const std::string &bytes, size_t offset) const {
    // One lit wall, one colour page and one complete UV2 corner stream.
    bake_revision::Records pages, bindings, streams;
    auto read = [&](const char *name, const char *key, bake_revision::Records &records) {
      const auto &rows = body[name];
      if (rows.size() != 1) return false;
      const auto &row = rows[0];
      const auto id = std::strtoull(row[key].str.c_str(), nullptr, 10);
      const auto size = size_t(row["size"].number());
      if (!id || !size || size > bytes.size() - offset) return false;
      records[id].assign(bytes.begin() + offset, bytes.begin() + offset + size);
      offset += size;
      return true;
    };
    const bool complete = read("pages", "id", pages) && read("bindings", "owner", bindings) &&
                          read("corners", "owner", streams) && offset == bytes.size();
    CHECK(complete);
    if (!complete) return false;
    CHECK(body["clears"].size() == 0 && body["directLights"].size() == 0);
    CHECK(body["bake127"].str == bake_revision::content_id({pages, bindings, streams, {}, {}}));
    const auto &page = *pages.begin();
    ll125::AtlasPage pixels;
    ll125::AtlasBinding binding;
    CHECK(ll125::decode_atlas(page.second, page.first, pixels));
    CHECK(bindings.count(owner) && ll125::decode_binding(bindings.at(owner), binding));
    CHECK(binding.page == page.first && binding.lighting == lighting);
    const bool matches = streams.count(owner) && matches_corners(streams.at(owner));
    CHECK(matches);
    return matches;
  }

  void receive(const Json &msg, const std::string &bin, net::LineClient &client) {
    const ll125::Binding binding{msg["peer"].str, msg["scene"].str, msg["session"].str};
    if (!receiver) receiver = std::make_unique<ll125::TransferQueue>(binding);
    const ll125::TransferChunk chunk{{binding, "atlas", std::strtoull(msg["rev"].str.c_str(), nullptr, 10),
        size_t(msg["total"].number()), size_t(msg["offset"].number()), uint32_t(msg["crc"].number())},
        size_t(msg["raw"].number()), msg["codec"].str, bin};
    if (!chunk.cursor.offset) ++starts;
    std::string bytes;
    CHECK(receiver->receive(chunk, bytes));
    if (bytes.empty()) return;
    ++completed;
    const auto end = bytes.find('\n');
    CHECK(end != std::string::npos);
    if (end == std::string::npos) return;
    JsonParser parser{bytes.data(), bytes.data() + end};
    const auto atlas = parser.value();
    CHECK(parser.ok && atlas["t"].str == "ll125_atlas" && atlas["revision"].str == msg["rev"].str);
    CHECK(ll125::matches(binding, {atlas["peer"].str, atlas["scene"].str, atlas["session"].str}));
    if (!check_body(atlas["body"], bytes, end + 1)) return;
    JsonWriter ack;
    ack.obj().key("t").str("ll125_ack").key("v").integer(1).key("version").integer(1)
        .key("feature").str("atlas").key("peer").str(binding.peer).key("scene").str(binding.scene)
        .key("session").str(binding.session).key("owner").str("0")
        .key("revision").str(atlas["revision"].str).key("status").str("applied").end();
    CHECK(client.send(ack.out));
  }
};
}  // namespace

void test_link_history_session() {
  namespace hs = bl::history_session;
  using hs::Decision;
  test("Live Link keeps the previous completed source for Recovery under its project and mesh", [] {
    const auto root = session_project();
    const auto prefs = fs::join(root, "prefs");
    const hs::Scope scope{"project", "branch", "scene"};
    const auto key = hs::stream(scope, 42);
    CHECK(!key.empty());
    CHECK(key != hs::stream({"project", "other", "scene"}, 42));
    CHECK(key != hs::stream(scope, 43));
    hs::Session session(prefs, root);
    CHECK(session.release(key, 1, "before") == Decision::Send);
    CHECK(session.release(key, 2, "before") == Decision::Send);
    CHECK(session.release(key, 3, "after") == Decision::Send);
    CHECK(session.release(key, 2, "stale") == Decision::Skip);
    LinkHistory history(hs::cache(prefs, root));
    std::vector<LinkHistoryEntry> rows;
    CHECK(history.list(rows) && rows.size() == 1);
    if (rows.empty()) return;
    std::string bytes;
    CHECK(history.read(rows[0].change, bytes) && bytes == "before");
    CHECK(rows[0].change.revision == 2);
    RevisionJournal journal(key);
    HistoryRestore restore(journal);
    int visits = 0;
    HistoryRestore::Prepare prepare = [](RestoreSide, const std::string &, const RecoveryRecord &)
        -> std::unique_ptr<PreparedRestore> { return {}; };
    hs::Visitor visit = [&](HistoryRestore &, uint64_t, uint64_t, const HistoryRestore::Prepare &) {
      ++visits;
      return true;
    };
    CHECK(!hs::recover(rows[0], scope, 43, restore, 4, 0, prepare, visit));
    CHECK(!hs::recover(rows[0], scope, 42, restore, 2, 0, prepare, visit));
    CHECK(hs::recover(rows[0], scope, 42, restore, 4, 0, prepare, visit));
    CHECK(visits == 1);
  });

  test("A failed mesh backup prompts again when geometry changes after overwrite was chosen", [] {
    const auto root = session_project();
    project_settings::Store settings;
    CHECK(settings.read(root));
    CHECK(settings.set("backup_failure", "ask"));
    CHECK(settings.set("history_storage", "engine"));
    CHECK(settings.write(root));
    hs::Session session(fs::join(root, "prefs"), root);
    CHECK(session.release("wall", 1, "before") == Decision::Send);
    CHECK(session.release("wall", 2, "after") == Decision::Retry);
    auto prompt = session.prompt();
    CHECK(prompt.has_value());
    if (!prompt) return;
    session.answer(*prompt, BackupChoice::Overwrite);
    CHECK(session.release("wall", 3, "different") == Decision::Retry);
    prompt = session.prompt();
    CHECK(prompt.has_value());
    if (!prompt) return;
    session.answer(*prompt, BackupChoice::Skip);
    CHECK(session.release("wall", 4, "different") == Decision::Skip);
    CHECK(!session.prompt());
    CHECK(session.release("wall", 5, "different") == Decision::Retry);
    prompt = session.prompt();
    CHECK(prompt.has_value());
    if (!prompt) return;
    session.answer(*prompt, BackupChoice::Overwrite);
    CHECK(session.release("wall", 6, "different") == Decision::Send);
  });

  test("Pause holds every source when the last of 200 backups fails, including arrivals", [] {
    const auto root = session_project();
    project_settings::Store settings;
    CHECK(settings.read(root) && settings.set("backup_failure", "pause") && settings.write(root));
    const auto prefs = fs::join(root, "prefs");
    hs::Session session(prefs, root);
    std::vector<hs::Pending> old, next;
    for (int i = 1000; i < 1200; ++i) {
      const auto name = std::to_string(i);
      old.push_back(hs::stage(name, 1, std::make_shared<const std::string>(name)));
      next.push_back(hs::stage(name, 2, std::make_shared<const std::string>("changed")));
    }
    CHECK(session.prepare(old));
    for (auto &ticket : old) ticket->accepted = true;
    const auto cache = history_cache_path(hs::cache(prefs, root));
    CHECK(!cache.empty());
    if (cache.empty()) return;
    const auto broken = (cache / (net::sha256("1199") + ".blob")).u8string();
    CHECK(fs::make_dirs(cache.u8string()) && fs::write_file(broken, "damaged"));
    CHECK(!session.prepare(next));
    for (auto &ticket : next) CHECK(ticket->decision == Decision::Retry && !ticket->accepted);
    next.push_back(hs::stage("arrival", 1, std::make_shared<const std::string>("new")));
    CHECK(!session.prepare(next));
    CHECK(next.back()->decision == Decision::Retry);
    CHECK(fs::remove_file(broken));
    CHECK(session.prepare(next));
    for (auto &ticket : next) CHECK(ticket->decision == Decision::Send);
  });

  test("A cancelled or superseded final never becomes the previous accepted source", [] {
    const auto root = session_project();
    const auto prefs = fs::join(root, "prefs");
    hs::Session session(prefs, root);
    CHECK(session.release("wall", 1, "A") == Decision::Send);
    auto held = hs::stage("wall", 2, std::make_shared<const std::string>("B"));
    CHECK(session.prepare({held}) && held->decision == Decision::Send);
    auto superseding = hs::stage("wall", 3, std::make_shared<const std::string>("C"));
    CHECK(session.prepare({superseding}) && held->cancelled);
    superseding->cancelled = true;
    CHECK(session.release("wall", 4, "D") == Decision::Send);
    std::vector<LinkHistoryEntry> rows;
    CHECK(LinkHistory(hs::cache(prefs, root)).list(rows));
    CHECK(rows.size() == 1 && rows.front().change.revision == 1 && rows.front().sha256 == net::sha256("A"));
  });

  test("Engine recovery copies retain a frozen wall under later count pressure", [] {
    const auto root = session_project();
    const auto engine = fs::join(root, "engine");
    project_settings::Store settings;
    CHECK(settings.read(root) && settings.set("history_storage", "engine") && settings.write(root));
    hs::Session session(fs::join(root, "prefs"), root, engine);
    HistoryLimits limits;
    limits.counts["wall"] = 2;
    limits.frozen.emplace("wall", 1);
    for (int i = 1; i <= 5; ++i)
      CHECK(session.release("wall", i, std::to_string(i), limits) == Decision::Send);
    std::vector<LinkHistoryEntry> rows;
    CHECK(LinkHistory(engine).list(rows));
    CHECK(rows.size() == 2 && rows[0].change.revision == 1 && rows[1].change.revision == 4);
  });

  auto paused_batch = [](bool saved, bool with_atlas) {
    namespace disk = std::filesystem;
    const auto root = disk::u8path(session_project());
    const auto project = root / "project";
    const std::string scene(32, 'a');
    disk::create_directories(project / ".git");
    disk::create_directory(project / "room.ll125");
    std::ofstream(project / "room") << "scene";
    std::ofstream(project / ".git/HEAD") << "ref: refs/heads/main\n";
    std::ofstream(project / "room.ll125/identity") << scene;
    project_settings::Store settings;
    CHECK(settings.read(project.u8string()) && settings.set("backup_failure", "pause") &&
          settings.write(project.u8string()));
    Editor ed;
    ed.init_headless(640, 400);
    ed.command("create Cube");
    auto *g = ed.active_object_for_test();
    CHECK(g && g->mesh_filter());
    if (!g || !g->mesh_filter()) return;
    std::map<uint64_t, GameObject *> walls{{g->id, g}};
    for (int i = 1; i < 200; ++i) {
      auto *wall = ed.scene().create("Wall " + std::to_string(i));
      wall->add<MeshFilter>()->mesh = mesh_copy(*g->mesh_filter()->mesh);
      wall->add<MeshRenderer>()->main_material();
      walls[wall->id] = wall;
    }
    g->add<LODGroupComponent>()->levels = 2;
    RecoveryAtlas atlas;
    if (with_atlas) {
      g->mesh_renderer()->contribute_gi = true;
      ed.scene().lighting.texels_per_unit = 16;
      ed.scene().lighting.directional_mode = 0;
    }
    livelink::Link link;
    CHECK(link.start(0));
    if (saved) {
      ed.scene().path = (project / "room").u8string();
      CHECK(link.use_saved_scene(project.u8string(), ed.scene(), 1, true));
    }
    link.revision_context((root / "state").u8string(), project.u8string(), (project / "room").u8string(), scene, 1);
    net::LineClient client;
    CHECK(client.connect(link.port()));
    JsonWriter hello;
    hello.obj().key("t").str("client");
    if (with_atlas) hello.key("app").str("Unity");
    hello.key("ll125").str(with_atlas
        ? "1|receiver-a|ready|geometry126=1,managed127=1,save1549=1,atlas=1,bake127=1,transport=1,ack=1"
        : "1|receiver-a|ready|geometry126=1,managed127=1")
         .key("pair126").str(link.enable_pairing()).end();
    CHECK(client.send(hello.out));
    double now = 0;
    std::map<uint64_t, std::string> received;
    std::map<uint64_t, std::string> original;
    std::string level;
    std::string original_level;
    bool resumed = false;
    size_t frames = 0;
    auto pump = [&] {
      link.tick(ed.scene(), false, now += 0.1, nullptr, 1, scene);
      link.wait_meshes_for_test();
      std::string line, bytes;
      while (client.read(line, bytes, 10)) {
        ++frames;
        JsonParser parser{line.data(), line.data() + line.size()};
        const auto msg = parser.value();
        if (with_atlas) {
          CHECK(parser.ok && msg["t"].str != "lightmap" && msg["t"].str != "lightmapbind");
          if (msg["t"].str == "ll125_chunk" && msg["key"].str == "atlas") {
            // Check the first chunk in wire order, even if the final mesh arrives in this pump.
            CHECK(resumed && received.size() == walls.size() && !level.empty() && level != original_level);
            for (const auto &[id, hash] : received) CHECK(original.count(id) && hash != original.at(id));
            atlas.receive(msg, bytes, client);
            continue;
          }
        }
        const auto id = uint64_t(msg["id"].number());
        if (!walls.count(id) || msg["meshSource"].str.empty()) continue;
        const bool base = msg["t"].str == "mesh";
        const bool lod = id == g->id && msg["t"].str == "lodmesh" && msg["level"].integer() == 1;
        if (!base && !lod) continue;
        CHECK(!bytes.empty());
        if (with_atlas && resumed) {
          CHECK(!atlas.starts);
          CHECK(msg["revision126"].type == Json::Null || msg["revision126"]["op"].str == "final");
        }
        if (base) received[id] = net::sha256(bytes);
        if (lod)
          level = net::sha256(bytes);
      }
    };
    for (int i = 0; i < 100 && (received.size() != walls.size() || level.empty()); ++i) pump();
    if (received.size() != walls.size() || level.empty())
      std::printf("    Initial snapshot after 100 pumps: %zu/%zu walls, LOD %d\n",
                  received.size(), walls.size(), !level.empty());
    CHECK(received.size() == walls.size() && !level.empty());
    if (received.size() != walls.size() || level.empty()) return;
    original = received;
    original_level = level;
    if (with_atlas) {
      const auto peers = link.sessions().status();
      CHECK(peers.size() == 1 && peers.front().persistent && peers.front().transport);
      CHECK(atlas.starts == 0 && atlas.completed == 0);
    }
    const auto original_position = g->mesh_filter()->mesh->positions[0];
    std::map<std::string, std::string> ordered;
    for (const auto &[id, hash] : received) ordered[hs::stream(link.instance_scope(), id)] = hash;
    const auto cache = history_cache_path(hs::cache(root.u8string(), project.u8string()));
    CHECK(!cache.empty());
    if (cache.empty()) return;
    const auto broken = (cache / (ordered.rbegin()->second + ".blob")).u8string();
    CHECK(fs::make_dirs(cache.u8string()) && fs::write_file(broken, "damaged"));
    received.clear();
    level.clear();
    for (const auto &[id, wall] : walls) {
      auto &mesh = mesh_make_mutable(wall->mesh_filter()->mesh);
      mesh->positions[0].x += 0.2f;
      mesh->touch();
    }
    if (saved) {
      link.saved_revision(ed.scene().clone(), 1);
      if (with_atlas) atlas.save(ed, *g, link);
      // Restore one live wall to its original shape. Its saved payload must still change.
      auto &live = mesh_make_mutable(g->mesh_filter()->mesh);
      live->positions[0] = original_position;
      live->touch();
    }
    constexpr int pause_pumps = 10;
    for (int i = 0; i < pause_pumps; ++i) pump();
    if (!received.empty() || !level.empty())
      std::printf("    Paused after %d pumps: %zu walls, LOD %d\n", pause_pumps, received.size(), !level.empty());
    CHECK(received.empty() && level.empty());
    if (with_atlas) CHECK(atlas.starts == 0 && atlas.completed == 0);
    if (saved) link.take_activity();
    CHECK(fs::remove_file(broken));
    if (saved) {
      bool woke = false;
      for (int i = 0; i < 1000 && !woke; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        woke = link.take_activity();
      }
      CHECK(woke);
    }
    resumed = true;
    // The worker retries after one real second, independent of the simulated tick clock.
    // The old 400-pump limit expired with 181 walls while the queue was still draining.
    constexpr int recovery_limit = 800;
    int recovery_pumps = 0;
    while (recovery_pumps < recovery_limit && (received.size() != walls.size() || level.empty())) {
      pump();
      ++recovery_pumps;
      // Once delivery resumes, an idle editor must wake itself for the last retry.
      if (saved && !received.empty() && !link.has_pending_work() && !link.sessions().has_pending_transfer()) break;
    }
    size_t changed = 0;
    for (const auto &[id, hash] : received)
      if (hash != original.at(id)) ++changed;
    const bool changed_level = !level.empty() && level != original_level;
    if (changed != walls.size() || !changed_level)
      std::printf("    Recovery after %d pumps: %zu/%zu walls, %zu changed, LOD %d, changed %d\n",
                  recovery_pumps, received.size(), walls.size(), changed, !level.empty(), changed_level);
    CHECK(received.size() == walls.size() && !level.empty());
    CHECK(changed == walls.size() && changed_level);
    if (saved) {
      for (int i = 0; i < 12 && link.has_pending_work(); ++i) pump();
      CHECK(!link.has_pending_work());
    }
    if (with_atlas) {
      auto acknowledged = [&] {
        const auto peers = link.sessions().status();
        return peers.size() == 1 && peers.front().persistent && peers.front().applied == 1 &&
               !peers.front().rejected && !peers.front().bake_pending;
      };
      for (int i = 0; i < 160 && !acknowledged(); ++i) pump();
      CHECK(acknowledged() && atlas.starts == 1 && atlas.completed == 1 && atlas.receiver && !atlas.receiver->depth());
      const auto before_idle = frames;
      for (int i = 0; i < 24; ++i) pump();
      CHECK(frames == before_idle && acknowledged() && !link.has_pending_work() &&
            !link.sessions().has_pending_transfer());
    }
    link.stop();
  };
  test("Paired Live Link sends no changed base or LOD when the last wall pauses the batch", [&] {
    paused_batch(false, false);
  });
  test("Paired Live Link sends no changed base or LOD when the last wall pauses the saved batch", [&] {
    paused_batch(true, false);
  });
  test("1666: the saved atlas follows all 200 recovered walls and the LOD exactly once", [&] {
    paused_batch(true, true);
  });

  test("Engine cache changes preserve pending retries and a frozen revision survives reopen", [] {
    const auto root = session_project();
    const auto prefs = fs::join(root, "prefs");
    const auto first = fs::join(root, "engine-one");
    const auto second = fs::join(root, "engine-two");
    project_settings::Store settings;
    CHECK(settings.read(root) && settings.set("history_storage", "engine") && settings.write(root));
    hs::Session session(prefs, root);
    CHECK(session.release("wall", 1, "A") == Decision::Send);
    CHECK(session.release("wall", 2, "B") == Decision::Retry);
    session.engine_cache(first);
    auto retry = hs::stage("wall", 3, std::make_shared<const std::string>("B"));
    CHECK(session.prepare({retry}, {}, {{"copy", "wall"}}) && retry->decision == Decision::Send);
    retry->accepted = true;
    session.engine_cache(second);
    CHECK(session.release("wall", 4, "C") == Decision::Send);
    std::vector<LinkHistoryEntry> rows;
    CHECK(LinkHistory(first).list(rows) && rows.size() == 1 && rows.front().change.revision == 1);
    CHECK(LinkHistory(second).list(rows) && rows.size() == 1 && rows.front().change.revision == 3);
    hs::Session reopened(prefs, root, second);
    HistoryLimits limits;
    limits.counts["wall"] = 2;
    CHECK(reopened.release("wall", 5, "C", limits) == Decision::Send);
    CHECK(reopened.release("wall", 6, "D", limits) == Decision::Send);
    CHECK(LinkHistory(hs::cache(prefs, root)).list(rows));
    CHECK(rows.size() == 2 && rows.front().change.revision == 1 && rows.back().change.revision == 5);
  });

  auto visibility_session = [](bool unity, bool ordinary, bool with_probe = false) {
    namespace disk = std::filesystem;
    const auto root = disk::u8path(session_project());
    const auto project = root / "project";
    const std::string token(32, 'a');
    CHECK(disk::create_directories(project / ".git"));
    CHECK(disk::create_directory(project / "gallery.scene.ll125"));
    CHECK(fs::write_file((project / ".git/HEAD").u8string(), "ref: refs/heads/main\n"));
    CHECK(fs::write_file((project / "gallery.scene.ll125/identity").u8string(), token));
    Scene scene;
    scene.path = (project / "gallery.scene").u8string();
    auto *wrap = scene.create(ordinary ? "Wall" : "Dome graphic");
    auto *decal = ordinary ? nullptr : wrap->add<SurfaceDecal>();
    if (ordinary) wrap->add<ColliderComponent>()->fit = false;
    wrap->add<MeshFilter>()->mesh = primitives::plane(1, 1);
    auto *renderer = wrap->add<MeshRenderer>();
    renderer->main_material();
    // An authored renderer and a collider-only fitting mesh both start invisible.
    // The receiver needs to distinguish them even before the mesh payload arrives.
    GameObject *helper = nullptr;
    if (with_probe) {
      wrap->add<ReflectionProbeComponent>();
      helper = scene.create("Trigger fit");
      helper->add<MeshFilter>()->mesh = primitives::plane(1, 1);
      helper->add<ColliderComponent>()->fit = false;
    }
    auto *child = scene.create("Label");
    scene.set_parent(child, wrap);
    wrap->set_local_position({4, 2, -1});
    child->set_local_position({1, -3, 2});
    auto *uv = scene.create("Floor graphic");
    uv->add<SurfaceDecal>()->output = 1;
    uv->add<MeshFilter>();
    // The Inspector disables the renderer but retains the evaluated patch when hidden.
    auto visibility = [&](bool visible, bool enabled) {
      if (decal) {
        decal->visible = visible;
        decal->enabled = enabled;
      }
      renderer->enabled = visible && enabled;
    };
    visibility(false, true);
    CHECK(save_scene(scene, scene.path));
    livelink::Link link;
    CHECK(link.start(0));
    link.revision_context((root / "state").u8string(), project.u8string(), scene.path, token, 1);
    CHECK(link.use_saved_scene(project.u8string(), scene, 1, true));
    net::LineClient client;
    CHECK(client.connect(link.port()));
    JsonWriter hello;
    hello.obj().key("t").str("client").key("app").str(unity ? "Unity 2022" : "Godot")
        .key("ll125").str("1|receiver-a|ready|geometry126=1,managed127=1,save1549=1")
        .key("pair126").str(link.enable_pairing()).end();
    CHECK(client.send(hello.out));

    double now = 0;
    int objects = 0, meshes = 0, children = 0, colliders = 0;
    int child_transforms = 0, probes = 0, helpers = 0;
    bool render = false;
    Json label, position;
    auto pump = [&] {
      link.tick(scene, false, now += .1, nullptr, 1, token);
      link.wait_meshes_for_test();
      std::string line, bytes;
      while (client.read(line, bytes, 10)) {
        JsonParser parser{line.data(), line.data() + line.size()};
        const auto msg = parser.value();
        CHECK(parser.ok);
        const auto &type = msg["t"].str;
        if (type != "object" && type != "mesh" && type != "delete" && type != "transform" && type != "collider" && type != "reflectionprobe") continue;
        const auto id = uint64_t(msg["id"].number());
        CHECK(id != uv->id && type != "delete");
        if (helper && id == helper->id && type == "object") {
          ++helpers;
          CHECK(msg["kind"].str == "mesh" && msg["hasCollider"].b);
          CHECK(msg["renderMesh"].type == Json::Bool && !msg["renderMesh"].b);
          CHECK(!msg["hasRenderer"].b);
        }
        if (id == child->id && type == "object") {
          ++children;
          label = msg;
          position = msg["position"];
        }
        if (id == child->id && type == "transform") {
          ++child_transforms;
          position = msg["position"];
        }
        if (id == wrap->id && type == "collider") {
          ++colliders;
          CHECK(ordinary && msg["shape"].str == "box");
        }
        if (id != wrap->id) continue;
        if (type == "reflectionprobe") {
          ++probes;
          CHECK(with_probe && !msg["none"].b && msg["mode"].str == "baked");
        }
        if (type == "mesh") {
          ++meshes;
          CHECK(!bytes.empty());
        }
        if (type == "object") {
          ++objects;
          CHECK(msg["name"].str == wrap->name && msg["kind"].str == "mesh");
          CHECK(msg["active"].type == Json::Bool && msg["renderMesh"].type == Json::Bool);
          CHECK(msg["hasCollider"].type == Json::Bool && msg["hasCollider"].b == ordinary);
          if (unity) CHECK(msg["active"].b);
          if (!msg["renderMesh"].b)
            CHECK(msg["hasRenderer"].type == Json::Bool && msg["hasRenderer"].b);
          render = unity ? msg["renderMesh"].b : msg["active"].b;
        }
      }
    };
    // A hidden parent suppresses its descendants on receivers that only support active.
    // Compare the last delivered placement, including the mirrored X coordinate.
    auto check_label = [&](bool shown) {
      const bool attached = unity || shown;
      CHECK(label["active"].b && label["parent"].number(-1) == (attached ? double(wrap->id) : 0));
      CHECK(position.size() == 3);
      CHECK(position[0].number() == (attached ? -child->local().position.x : -5));
      CHECK(position[1].number() == (attached ? -3 : -1));
      CHECK(position[2].number() == (attached ? 2 : 1));
    };
    for (int i = 0; i < 100 && (!objects || !children || !meshes || (ordinary && !colliders)); ++i) pump();
    for (int i = 0; i < 4; ++i) pump();
    CHECK(objects == 1 && children == 1 && meshes == 1 && !render);
    CHECK(colliders == (ordinary ? 1 : 0));
    if (with_probe) CHECK(probes == 1 && helpers == 1);
    check_label(false);

    auto change = [&](bool visible, bool enabled) {
      objects = children = child_transforms = 0;
      visibility(visible, enabled);
      for (int i = 0; i < 5; ++i) pump();
      CHECK(objects == 0 && meshes == 1 && children == 0 && child_transforms == 0);
      CHECK(save_scene(scene, scene.path));
      link.saved_revision(scene.clone(), 1);
      for (int i = 0; i < 100 && (!objects || (!unity && !children)); ++i) pump();
      for (int i = 0; i < 4; ++i) pump();
      CHECK(objects == 1 && render == (visible && enabled));
      CHECK(meshes == 1 && (unity || children == 1));
      CHECK(colliders == (ordinary ? 1 : 0));
      check_label(visible && enabled);
    };
    change(true, true);
    change(false, true);
    // Opposite edits cancel in world space. An ordinary local transform on a
    // detached child would move it from X = -5 to X = 0 on the receiver.
    if (!ordinary) {
      wrap->set_local_position({5, 2, -1});
      child->set_local_position({0, -3, 2});
      children = child_transforms = 0;
      for (int i = 0; i < 5; ++i) pump();
      CHECK(children == 0 && child_transforms == 0);
      CHECK(save_scene(scene, scene.path));
      link.saved_revision(scene.clone(), 1);
      for (int i = 0; i < 12; ++i) pump();
      if (unity) CHECK(children || child_transforms);
      CHECK(meshes == 1 && !render);
      check_label(false);
    }
    change(true, true);
    change(true, false);
    change(true, true);
    link.stop();
  };
  test("1673 Saved wrapped decals hide and reappear on the same Unity object without losing children", [&] {
    visibility_session(true, false);
  });
  test("1673 A saved wrapped decal switches visibility on a receiver that uses active", [&] {
    visibility_session(false, false);
  });
  test("1673 Hiding a wall renderer in Unity keeps its collider, children and mesh", [&] {
    visibility_session(true, true);
  });
  test("1675 A hidden wall still sends its enabled reflection probe and differs from a trigger helper", [&] {
    visibility_session(true, true, true);
  });

  test("1676 Saving a light on a mesh updates the same object and removing it leaves the mesh in place", [] {
    namespace disk = std::filesystem;
    const auto root = disk::u8path(session_project());
    const auto project = root / "project";
    const std::string token(32, 'a');
    CHECK(disk::create_directories(project / ".git"));
    CHECK(disk::create_directory(project / "room.scene.ll125"));
    CHECK(fs::write_file((project / ".git/HEAD").u8string(), "ref: refs/heads/main\n"));
    CHECK(fs::write_file((project / "room.scene.ll125/identity").u8string(), token));
    Scene scene;
    scene.path = (project / "room.scene").u8string();
    auto *fixture = scene.create("Wall lamp");
    fixture->add<MeshFilter>()->mesh = primitives::plane(1, 1);
    fixture->add<MeshRenderer>()->main_material();
    CHECK(save_scene(scene, scene.path));
    livelink::Link link;
    CHECK(link.start(0));
    link.revision_context((root / "state").u8string(), project.u8string(), scene.path, token, 1);
    CHECK(link.use_saved_scene(project.u8string(), scene, 1, true));
    net::LineClient client;
    CHECK(client.connect(link.port()));
    JsonWriter hello;
    hello.obj().key("t").str("client").key("app").str("Unity 2022")
        .key("ll125").str("1|receiver-a|ready|geometry126=1,managed127=1,save1549=1")
        .key("pair126").str(link.enable_pairing()).end();
    CHECK(client.send(hello.out));

    double now = 0;
    int objects = 0, lights = 0, meshes = 0;
    bool has_light = false;
    Json lamp;
    auto pump = [&] {
      link.tick(scene, false, now += .1, nullptr, 1, token);
      link.wait_meshes_for_test();
      std::string line, bytes;
      while (client.read(line, bytes, 10)) {
        JsonParser parser{line.data(), line.data() + line.size()};
        const auto msg = parser.value();
        CHECK(parser.ok);
        const auto &type = msg["t"].str;
        if (type != "object" && type != "mesh" && type != "light" && type != "delete") continue;
        CHECK(msg["id"].number() == double(fixture->id) && type != "delete");
        if (type == "mesh") {
          ++meshes;
          CHECK(!bytes.empty());
        }
        if (type == "object") {
          ++objects;
          CHECK(msg["name"].str == fixture->name && msg["kind"].str == "mesh");
          CHECK(msg["active"].b && msg["renderMesh"].b && msg["hasLight"].type == Json::Bool);
          has_light = msg["hasLight"].b;
        }
        if (type == "light") {
          ++lights;
          CHECK(has_light && msg["sourceEnabled"].type == Json::Bool);
          lamp = msg;
        }
      }
    };
    for (int i = 0; i < 100 && (!objects || !meshes); ++i) pump();
    for (int i = 0; i < 4; ++i) pump();
    CHECK(objects == 1 && meshes == 1 && lights == 0 && !has_light);

    auto publish = [&](bool present, bool enabled) {
      const bool presence_changed = has_light != present;
      objects = lights = 0;
      for (int i = 0; i < 5; ++i) pump();
      CHECK(objects == 0 && lights == 0 && meshes == 1);
      CHECK(save_scene(scene, scene.path));
      link.saved_revision(scene.clone(), 1);
      for (int i = 0; i < 100 && !(present ? lights : objects); ++i) pump();
      for (int i = 0; i < 4; ++i) pump();
      CHECK(has_light == present && meshes == 1);
      CHECK(objects == (presence_changed ? 1 : 0));
      CHECK(lights == (present ? 1 : 0));
      if (present) {
        CHECK(lamp["sourceEnabled"].b == enabled);
        CHECK(lamp["type"].str == "point" && lamp["intensity"].number() == 3);
      }
    };
    auto *light = fixture->add<Light>();
    light->type = 1;
    light->intensity = 3;
    publish(true, true);
    light->enabled = false;
    publish(true, false);
    light->enabled = true;
    publish(true, true);
    fixture->remove_component(light);
    publish(false, false);
    link.stop();
  });

  auto conversion_session = [](bool initial_uv) {
    namespace disk = std::filesystem;
    const auto root = disk::u8path(session_project());
    const auto project = root / "project";
    const std::string token(32, 'a');
    CHECK(disk::create_directories(project / ".git"));
    CHECK(disk::create_directory(project / "gallery.scene.ll125"));
    CHECK(fs::write_file((project / ".git/HEAD").u8string(), "ref: refs/heads/main\n"));
    CHECK(fs::write_file((project / "gallery.scene.ll125/identity").u8string(), token));
    Scene scene;
    scene.path = (project / "gallery.scene").u8string();
    auto *wall = scene.create("Wall");
    wall->add<MeshFilter>()->mesh = primitives::plane(2, 2);
    wall->add<MeshRenderer>()->main_material();
    auto *base = wall->add<DecalBase>();
    auto *graphic = scene.create("Sign");
    auto *decal = graphic->add<SurfaceDecal>();
    auto *filter = graphic->add<MeshFilter>();
    graphic->add<MeshRenderer>()->main_material();
    const auto id = std::to_string(graphic->id);
    auto convert = [&] {
      decal->output = 1;
      filter->mesh.reset();
      base->layers = id + " ";
    };
    GameObject *second = nullptr;
    if (initial_uv) {
      convert();
      // The same layer can occur on multiple material owners. Stale layer
      // IDs and disabled, hidden or engine-owned projectors are not evidence.
      second = scene.create("Second wall");
      second->add<MeshFilter>()->mesh = primitives::plane(2, 2);
      second->add<MeshRenderer>()->main_material();
      second->add<DecalBase>()->layers = id + " ";
      for (int i = 0; i < 4; ++i) {
        auto *other = scene.create("Excluded layer");
        auto *layer = other->add<SurfaceDecal>();
        layer->output = 1;
        if (i == 0) layer->enabled = false;
        if (i == 1) layer->visible = false;
        if (i == 2) other->active = false;
        if (i == 3) other->add<reference_apply::Marker>();
        base->layers += std::to_string(other->id) + " ";
      }
      base->layers += std::to_string(wall->id) + " 0 999999 18446744073709551616 ";
    } else {
      filter->mesh = primitives::plane(1, 1);
    }
    CHECK(save_scene(scene, scene.path));
    livelink::Link link;
    CHECK(link.start(0));
    link.revision_context((root / "state").u8string(), project.u8string(), scene.path, token, 1);
    CHECK(link.use_saved_scene(project.u8string(), scene, 1, true));
    net::LineClient client;
    CHECK(client.connect(link.port()));
    JsonWriter hello;
    hello.obj().key("t").str("client").key("app").str("Unity 2022")
        .key("ll125").str("1|receiver-a|ready|geometry126=1,managed127=1,recovery126=1,save1549=1")
        .key("pair126").str(link.enable_pairing()).end();
    CHECK(client.send(hello.out));

    double now = 0;
    int inventories = 0, objects = 0, meshes = 0, walls = 0;
    Json inventory;
    auto pump = [&] {
      link.tick(scene, false, now += .1, nullptr, 1, token);
      link.wait_meshes_for_test();
      std::string line, bytes;
      while (client.read(line, bytes, 10)) {
        JsonParser parser{line.data(), line.data() + line.size()};
        const auto msg = parser.value();
        CHECK(parser.ok);
        const auto &type = msg["t"].str;
        if (type == "inventory126") {
          ++inventories;
          inventory = msg;
          CHECK(msg["scene"].str == token && msg["revision"].type == Json::Str);
          continue;
        }
        CHECK(type != "delete");
        if (type != "object" && type != "mesh") continue;
        if (msg["id"].number() == double(graphic->id)) {
          if (type == "mesh") {
            ++meshes;
            CHECK(!bytes.empty());
          } else {
            ++objects;
            CHECK(msg["kind"].str == "mesh" && msg["name"].str == graphic->name);
            CHECK(msg["wrappedDecal"].type == Json::Bool && msg["wrappedDecal"].b);
            CHECK(msg["active"].b && msg["renderMesh"].b);
          }
        } else {
          CHECK(msg["id"].number() == double(wall->id) ||
                (second && msg["id"].number() == double(second->id)));
          if (type == "object") {
            ++walls;
            CHECK(msg["wrappedDecal"].type == Json::Bool && !msg["wrappedDecal"].b);
          }
        }
      }
    };
    bool first = true;
    auto expect = [&](bool wrapped, bool projected) {
      for (int i = 0; i < 100 && (!inventories || (wrapped && (!objects || !meshes))); ++i) pump();
      for (int i = 0; i < 4; ++i) pump();
      CHECK(inventories == 1 && objects == int(wrapped) && meshes == int(wrapped));
      const auto &owners = inventory["objects"];
      CHECK(owners.type == Json::Arr && owners.size() == size_t(1 + initial_uv + wrapped));
      int wall_count = 0, sign_count = 0, second_count = 0;
      for (const auto &owner : owners.arr) {
        CHECK(owner.type == Json::Str);
        if (owner.str == std::to_string(wall->id)) ++wall_count;
        if (owner.str == id) ++sign_count;
        if (second && owner.str == std::to_string(second->id)) ++second_count;
      }
      CHECK(wall_count == 1 && sign_count == int(wrapped) && second_count == int(initial_uv));
      const auto &uv = inventory["uvOnlyDecals"];
      if (projected) {
        CHECK(uv.type == Json::Arr && uv.size() == 1);
        CHECK(uv[0].type == Json::Str && uv[0].str == id);
      } else {
        CHECK(uv.type == Json::Null);
      }
      if (first) CHECK(walls == 1 + int(initial_uv));
      first = false;
      inventories = objects = meshes = walls = 0;
    };
    auto publish = [&](bool wrapped, bool projected) {
      for (int i = 0; i < 5; ++i) pump();
      CHECK(!inventories && !objects && !meshes && !walls);
      CHECK(save_scene(scene, scene.path));
      link.saved_revision(scene.clone(), 1);
      expect(wrapped, projected);
    };
    expect(!initial_uv, initial_uv);
    if (!initial_uv) {
      // A selected UV mode with a real fallback still sends its original mesh.
      // A pending conversion can drop the mesh before its layer is approved.
      convert();
      decal->needs_approval = true;
      publish(false, false);
      decal->needs_approval = false;
      publish(false, true);
      base->layers.clear();
      publish(false, false);
      base->layers = id + " ";
      publish(false, true);
      filter->mesh = primitives::plane(1, 1);
      decal->fallback_approved = true;
      publish(true, false);
      convert();
      publish(false, true);
      base->layers.clear();
      decal->output = 0;
      decal->fallback_approved = false;
      filter->mesh = primitives::plane(1, 1);
      publish(true, false);
    }
    for (int i = 0; i < 10; ++i) pump();
    CHECK(!inventories && !objects && !meshes && !walls);
    link.stop();
  };
  test("1679 Saved UV conversion retires only the confirmed wrap and restores the same mesh on rewrap", [&] {
    conversion_session(false);
  });
  test("1679 A first connection with a UV layer sends only its hosts and one projected ID", [&] {
    conversion_session(true);
  });

  auto preview_session = [](bool sequencer) {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.record_buttons_for_test(true);
    const std::string name = sequencer ? "R1697Sequence" : "R1697Animation";
    auto *root = ed.scene().create(name);
    root->set_local_position({2, 0, 0});
    ed.command("select " + name);
    ed.command("anim new " + name);
    ed.command("anim key . Position 0 0 0");
    ed.command("anim key . Position 0 60 6");
    ed.command("anim interp . Position 0 0 linear");
    const auto clip = ed.anim_clip_for_test();
    CHECK(clip != nullptr);
    if (!clip) return;
    if (sequencer) {
      ed.command("seq new " + name);
      ed.command("seq add \"" + clip->asset_path + "\" 0 0 " + name);
      ed.command("window Sequencer");
    } else {
      ed.command("layout Animation");
    }
    r34_steps(ed, 3);
    ed.command("save " + name);
    r34_steps(ed, 3);
    std::string saved;
    const bool clean = !ed.scene_dirty_for_test() && fs::read_file(ed.scene().path, saved);
    CHECK(clean && root->local().position.x == 2);
    if (!clean) return;
    const auto steps = ed.undo_steps_for_test();
    Recti preview, ruler;
    const bool visible = ed.button_rect_for_test(sequencer ? "Preview" : "anim:Preview", preview) &&
                         ed.button_rect_for_test(sequencer ? "seq_ruler" : "anim_ruler", ruler);
    CHECK(visible);
    if (!visible) return;
    const auto toggle = [&] { r34_click(ed, preview.x + preview.w / 2, preview.y + preview.h / 2); };
    toggle();
    CHECK((sequencer ? ed.seq_for_test().preview : ed.anim_preview_for_test()) && !ed.scene_dirty_for_test());
    // Animation adds space after the final key. Use the displayed range to click frame 30.
    const float span = sequencer ? ed.seq_for_test().end : ed.anim_frame_at_for_test(ruler.right());
    CHECK(span >= 30);
    if (!(span >= 30)) return;
    const int x = int(std::lround(30.0f * ruler.w / span));
    r34_click(ed, ruler.x + x, ruler.y + ruler.h / 2);
    CHECK_NEAR(root->local().position.x, 3.0f, 1e-4f);
    CHECK(!ed.scene_dirty_for_test());

    // Connect through the editor's first tick, with the preview still visible.
    const bool started = ed.livelink_start(0);
    CHECK(started);
    if (!started) return;
    auto *link = ed.livelink_for_test();
    link->set_interval_for_test(0);
    net::LineClient peer;
    CHECK(peer.connect(link->port()));
    if (!peer.connected()) return;
    bool received = false;
    for (int frame = 0; frame < 160 && !received; ++frame) {
      ed.step_frame_headless();
      std::string line, bytes;
      while (peer.read(line, bytes, 10)) {
        JsonParser parser{line.data(), line.data() + line.size()};
        const auto msg = parser.value();
        CHECK(parser.ok);
        if (msg["t"].str != "object" || msg["name"].str != name) continue;
        // The wire format mirrors X. The saved pose is 2, the preview is 3.
        CHECK(msg["position"][0].number() == -2);
        received = true;
      }
    }
    CHECK(received);
    CHECK_NEAR(root->local().position.x, 3.0f, 1e-4f);
    toggle();
    CHECK(!ed.scene_dirty_for_test() && ed.undo_steps_for_test() == steps);
    CHECK(root->local().position.x == 2);
    std::string after;
    CHECK(fs::read_file(ed.scene().path, after) && after == saved);
    peer.close();
    ed.livelink_stop();
    if (!sequencer) return;

    // A real sequence edit during Preview still needs saving after the pose goes back.
    toggle();
    const auto bar = fs::stem(clip->asset_path);
    ed.command("seq speed " + bar + " 2");
    auto sequence = ed.seq_for_test_sequence();
    CHECK(sequence && sequence->find(bar) && sequence->find(bar)->speed == 2);
    ed.step_frame_headless();
    CHECK(ed.scene_dirty_for_test());
    toggle();
    CHECK(ed.scene_dirty_for_test() && root->local().position.x == 2);
    toggle();
    toggle();
    CHECK(ed.scene_dirty_for_test());
  };
  test("1697: Live Link sends the saved pose during Animation Preview", [&] { preview_session(false); });
  test("1697: Sequencer Preview preserves saved status and Live Link sends the saved pose", [&] { preview_session(true); });
}
