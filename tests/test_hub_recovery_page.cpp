// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/editor/hub_recovery.h"
#include "../src/editor/hub_open.h"
#include "../src/core/hub_install.h"
#include "../src/editor/history_delivery.h"
#include "../src/editor/hub_shell_recovery.h"
#include "../src/editor/livelink.h"
#include "../src/scene/export.h"

#include <chrono>
#include <ctime>
#include <filesystem>
#include <thread>

namespace {
namespace disk = std::filesystem;

std::string recovery_path() {
  return disk::absolute(disk::u8path(test_dir()) /
                        ("recovery-page-" + std::to_string(test_run_stamp()))).u8string();
}

struct RecoveryFrames {
  hub::Shell shell;
  ui::Context ui;
  Image image;
  hub::DrawPage page;

  explicit RecoveryFrames(hub::RecoveryAccess access = {}) {
    hub::bind_recovery(std::move(access));
    page = hub::recovery_page();
    shell.navigate(hub::Section::Recovery);
    image.resize(1024, 900);
    ui.record_buttons = true;
    ui.font.load_system_ui_font(13);
  }

  void frame(std::vector<platform::Event> events = {}) {
    shell.frame(ui, image, events, page);
  }

  bool has(const char *name) const { return ui.button_rects.count(name) != 0; }

  void settle() {
    // Busy frames omit the navigation rows within Recovery.
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    do {
      std::this_thread::yield();
      frame();
    } while (!has("Project recovery") && std::chrono::steady_clock::now() < deadline);
    CHECK(has("Project recovery"));
  }

  void click(const char *name) {
    CHECK(has(name));
    if (!has(name)) return;
    click_rect(ui.button_rects.at(name));
  }

  void type_path(const std::string &path) {
    Recti field{};
    for (const auto &control : ui.controls)
      if (control.label == "New file (absolute path)") field = control.r;
    CHECK(!field.empty());
    if (field.empty()) return;
    click_rect(field);
    std::vector<platform::Event> events;
    const auto *cursor = path.data(), *end = cursor + path.size();
    while (cursor < end) {
      platform::Event e;
      e.type = platform::EventType::Text;
      e.codepoint = utf8_next(cursor, end);
      events.push_back(e);
    }
    frame(events);
    frame();
  }

  void click_rect(Recti r) {
    platform::Event e;
    e.x = r.x + r.w / 2;
    e.y = r.y + r.h / 2;
    e.type = platform::EventType::MouseDown;
    frame({e});
    e.type = platform::EventType::MouseUp;
    frame({e});
  }
};
}  // namespace

void run_hub_recovery_page_tests() {
  test("A missing standalone scene offers no import and recovery can be cancelled", [] {
    RecoveryFrames f;
    f.shell.request.scene = recovery_path() + ".scene";
    f.settle();
    CHECK(f.has("Find a standalone scene"));
    CHECK(!f.has("Import into existing project"));
    CHECK(!f.has("Open recovered project"));
    f.click("Mesh history");
    f.settle();
    CHECK(f.has("Choose closed mesh cache"));
    CHECK(!f.has("Choose project backup"));
    f.click("Deleted references");
    f.settle();
    CHECK(!f.has("Restore reference"));
    CHECK(!f.has("Choose closed mesh cache"));
    f.click("Cancel recovery");
    CHECK(f.shell.section == hub::Section::Projects);
    CHECK(!f.shell.result && !f.shell.target);
  });

  test("Dropping an upgrade backup waits for confirmation and preserves newer edits", [] {
    const auto root = recovery_path();
    fs::make_dirs(root + "/Assets");
    const auto file = root + "/Assets/wall.scene";
    CHECK(fs::write_file(file, "original"));
    std::string backup, error, bytes;
    CHECK(hub_install::prepare_upgrade(root, hub_install::Backup::Copy, backup, error));
    if (backup.empty()) return;
    CHECK(fs::write_file(file, "edited"));
    RecoveryFrames f;
    platform::Event e;
    e.type = platform::EventType::Drop;
    e.paths = {backup};
    f.frame({e});
    f.settle();
    CHECK(!f.shell.target && !fs::exists(backup + ".restored-1"));
    f.click("Restore as a separate project");
    f.settle();
    CHECK(!f.shell.target);
    f.click("Open recovered project");
    CHECK(f.shell.target.has_value());
    if (f.shell.target) {
      CHECK(f.shell.target->project != root);
      CHECK(fs::read_file(f.shell.target->project + "/Assets/wall.scene", bytes) && bytes == "original");
    }
    CHECK(fs::read_file(file, bytes) && bytes == "edited");
  });

  test("Downloading a selected snapshot writes its exact bytes only to an unused file", [] {
    hub::RecoveryAccess access;
    access.cache = recovery_path();
    const std::string payload("a\0b", 3);
    CHECK(LinkHistory(access.cache).store({"wall", 1, "first"}, payload));
    const auto file = recovery_path() + ".bin";
    RecoveryFrames f(access);
    f.frame();
    f.click("Mesh history");
    for (int attempt = 0; attempt < 2; ++attempt) {
      if (attempt) f.click("Refresh mesh history");
      f.settle();
      f.click("Select revision");
      f.settle();
      CHECK(!f.has("Download without overwriting"));
      if (!attempt) {
        f.type_path(file);
        CHECK(f.has("Download without overwriting"));
        f.click("Project recovery");
        f.settle();
        f.click("Mesh history");
        f.settle();
        CHECK(!f.has("Choose download file") && !fs::exists(file));
        f.click("Select revision");
        f.settle();
        CHECK(!f.has("Download without overwriting"));
      }
      f.type_path(file);
      CHECK(!f.has("Restore in Blendity and engine and resume sync"));
      f.click("Download without overwriting");
      f.settle();
      std::string bytes;
      CHECK(fs::read_file(file, bytes) && bytes == (attempt ? "existing" : payload));
      if (!attempt) CHECK(fs::write_file(file, "existing"));
    }
  });

  test("Mesh history waits for a revision and a restore mode and rejects an expired selection", [] {
    hub::RecoveryAccess access;
    access.cache = recovery_path();
    access.destination = "Room / Wall";
    LinkHistory history(access.cache);
    const ChangeRecord change{"wall", 1, "snapshot"};
    CHECK(history.store(change, "saved"));
    bool attempted = false;
    RevisionJournal journal("wall");
    HistoryRestore restore(journal);
    access.mesh = [&](const LinkHistoryEntry &selected, const hub::RecoveryAccess::Mesh &apply) {
      attempted = selected.change.revision == 1 && selected.bytes == 5;
      return apply(restore, 2, 1, [](RestoreSide, const std::string &, const RecoveryRecord &)
                   -> std::unique_ptr<PreparedRestore> { return nullptr; });
    };
    RecoveryFrames f(access);
    f.frame();
    f.click("Mesh history");
    f.settle();
    CHECK(!f.has("Choose download file"));
    f.click("Select revision");
    f.settle();
    CHECK(f.has("Choose download file"));
    CHECK(f.has("Restore in engine and pause sync for review"));
    CHECK(f.has("Restore in engine until next geometry edit"));
    CHECK(!attempted);
    CHECK(history.erase(change));
    f.click("Restore in Blendity and engine and resume sync");
    f.settle();
    CHECK(attempted && !journal.record());
    CHECK(!f.shell.target);
  });

  test("Deleted reference restore rechecks the selected copy after the preview", [] {
    const auto folder = recovery_path();
    fs::make_dirs(folder);
    Scene scene;
    reference_apply::References bindings(scene);
    reference_recovery::Store store(bindings, folder);
    const link_identity::Scope scope{"artist", "main", "room"};
    const link_identity::Target target{scope, "wall", "renderer", "panel"};
    const auto id = reference_identity::identify("Unity", scope, target, reference_identity::Origin::Native, Mat4{});
    CHECK(id.has_value());
    if (!id) return;
    auto mesh = std::make_shared<Mesh>();
    mesh->positions = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}};
    mesh->corner_verts = {0, 1, 2};
    mesh->face_offsets = {0, 3};
    reference_geometry::Geometry geometry{*id, mesh};
    ChangeRecord change{id->placement, 1, "wall"};
    CHECK(bindings.apply(change, geometry) == RevisionResult::Applied);
    const reference_inventory::Source source{"Unity", scope, 1};
    reference_inventory::Inventory batch(source, reference_inventory::Coverage::Partial, 1);
    batch.confirm_deleted(target);
    const auto evidence = batch.evaluate(source, target, bindings.record(change.stream), 2);
    project_settings::Store settings;
    const auto now = std::time(nullptr);
    CHECK(store.confirm(evidence, change, geometry, 2, settings, now));
    hub::RecoveryAccess access;
    access.destination = "Room";
    access.references = [&](const hub::RecoveryAccess::References &visit) {
      return visit(store, {});
    };
    RecoveryFrames f(access);
    f.frame();
    f.click("Deleted references");
    f.settle();
    CHECK(!bindings.find(change.stream));
    CHECK(store.expire(now + 8 * 86400));
    f.click("Restore reference");
    f.settle();
    CHECK(!bindings.find(change.stream));
    CHECK(!f.has("Restore reference"));
  });
  enum class Refusal { None, Clean, Edited, Saved };
  auto connected_restore = [](bool drop_prepare, bool drop_final, Refusal refusal = Refusal::None) {
    const auto scratch = recovery_path();
    struct LocalPrefs {
      std::string old = std::getenv("BLENDITY_PREFS_DIR") ? std::getenv("BLENDITY_PREFS_DIR") : "";
      ~LocalPrefs() { set_env("BLENDITY_PREFS_DIR", old); }
    } local;
    set_env("BLENDITY_PREFS_DIR", recovery_path());
    const auto prefs = hub_projects::preferences();
    std::string error;
    CHECK(project_files::create(scratch, error));
    // Hub opens a canonical project. An absolute temp path can still contain
    // an alias such as /var on macOS, which would hash to another history cache.
    const auto root = disk::canonical(disk::u8path(scratch)).u8string();
    const auto file = fs::join(root, "Assets/Scenes/room.scene");
    const auto storage = fs::join(prefs, "ll126-revisions");
    Scene scene;
    scene.path = file;
    auto *wall = scene.create("Wall");
    const auto original = primitives::cube();
    wall->add<MeshFilter>()->mesh = original;
    wall->add<MeshRenderer>()->main_material();
    CHECK(save_scene(scene, file));
    ll125::Workspace ws;
    ws.scope(root, file, 1);
    CHECK(ws.enable_identity());
    artist126::revisionwire::Provider earlier;
    CHECK(earlier.open({storage, root, file, ws.token, 1}));
    const auto key = history_session::stream(earlier.scope(), wall->id);
    const auto saved = primitives::cube(3);
    ExportItem item;
    item.name = "Earlier wall";
    item.mesh = saved.get();
    item.world = Mat4::identity();
    auto options = export_defaults(int(ExportFormat::GLB));
    options.materials = false;
    options.vertex_ids = true;
    const auto bytes = export_gltf({item}, options, true, "", nullptr);
    auto access = hub::closed_scene::select(prefs, file);
    CHECK(!access.mesh && !access.cache.empty() && !bytes.empty());
    CHECK(access.cache == history_session::cache(fs::parent(storage), root));
    LinkHistory history(access.cache);
    CHECK(history.store({key, 1, net::sha256(bytes)}, bytes));
    const auto exe = recovery_path();
    CHECK(fs::write_file(exe, "fixture"));
    const std::vector<hub_editors::Editor> editors{{"1.2.7", exe, {}, {}, true}};
    {
      RecoveryFrames blocked(access);
      blocked.frame();
      blocked.click("Mesh history");
      blocked.settle();
      blocked.click("Select revision");
      blocked.settle();
      auto writer = std::make_shared<const std::string>(root);
      blocked.shell.writing = writer;
      blocked.click("Restore in engine and pause sync for review");
      CHECK(!blocked.shell.target && !hub::mesh_review && !blocked.shell.error.empty());
      writer.reset();
      blocked.shell.target = startup::Request{root, file};
      blocked.shell.resolve(startup::dispatch_installed(*blocked.shell.target, editors, nullptr, false));
      CHECK(blocked.shell.result && blocked.shell.result->action == startup::Action::Open && !hub::mesh_review);
    }
    for (auto mode : {RestoreChoice::Review, RestoreChoice::EngineOnly, RestoreChoice::Both}) {
      RecoveryFrames frames(access);
      frames.frame();
      frames.click("Mesh history");
      frames.settle();
      frames.click("Select revision");
      frames.settle();
      CHECK(!frames.shell.target && !hub::mesh_review);
      frames.click(mode == RestoreChoice::Review ? "Restore in engine and pause sync for review" :
                   mode == RestoreChoice::Both ? "Restore in Blendity and engine and resume sync" :
                                                   "Restore in engine until next geometry edit");
      CHECK(frames.shell.target && frames.shell.target->scene == access.destination);
      CHECK(!hub::mesh_review);
      if (!frames.shell.target) return;
      CHECK(frames.shell.target->review && frames.shell.target->review->choice == mode);
      const auto opened = startup::dispatch_installed(*frames.shell.target, editors, nullptr, false);
      CHECK(opened.result.action == startup::Action::Open);
      frames.shell.resolve(opened);
      CHECK(!frames.shell.target);
      CHECK(hub::mesh_review && hub::mesh_review->choice == mode);
      if (!hub::mesh_review) return;
      CHECK(hub::mesh_review->entry.change.stream == key && earlier.current());
    }
    const auto request = *hub::mesh_review;
    for (auto choice : {RestoreChoice::Review, RestoreChoice::EngineOnly, RestoreChoice::Both}) {
      history_session::Delivery stage(key);
      CHECK(stage.prepare(history, request.entry, earlier.scope(), wall->id, 2, 9, choice, 1));
      CHECK(stage.frame == bytes && bool(stage.source) == (choice == RestoreChoice::Both));
      CHECK(stage.policy.allows_sync() == (choice != RestoreChoice::Review));
      CHECK(stage.policy.allows_geometry(9) == (choice == RestoreChoice::Both));
      stage.policy.resume();
      CHECK(stage.policy.allows_geometry(10));
    }
    history_session::Delivery rejected(key);
    CHECK(!rejected.prepare(history, request.entry, earlier.scope(), wall->id, 2, 9, RestoreChoice::Both, 0));
    CHECK(!rejected.journal.record() && rejected.frame.empty() && !rejected.source);
    hub::mesh_review.reset();
    livelink::Link link;
    CHECK(link.start(0));
    link.revision_context(storage, root, file, ws.token, 1);
    const auto code = link.enable_pairing();
    CHECK(!code.empty());
    link.allow_references(true);
    CHECK(!link.review_mesh(scene, wall->id, request.entry, request.choice, request.scene_digest));
    net::LineClient receiver;
    CHECK(receiver.connect(link.port()));
    JsonWriter hello;
    hello.obj().key("t").str("client").key("ll125").str(
        "1|receiver-a|ready|geometry126=1,managed127=1,recovery126=1,history127=1,ack=1")
        .key("pair126").str(code).end();
    CHECK(receiver.send(hello.out));
    double now = 0;
    auto tick = [&] {
      link.tick(scene, false, now += 0.05, nullptr, 1, ws.token);
      link.wait_meshes_for_test();
    };
    std::string line, payload;
    bool started = false;
    for (int i = 0; i < 100 && !started; ++i) {
      tick();
      while (receiver.read(line, payload, 5)) {}
      started = link.review_mesh(scene, wall->id, request.entry, request.choice, request.scene_digest);
    }
    CHECK(started);
    if (!started) return;
    Json frame;
    for (int i = 0; i < 100 && !frame["history127"].b; ++i) {
      tick();
      while (receiver.read(line, payload, 5)) {
        JsonParser parser{line.data(), line.data() + line.size()};
        frame = parser.value();
        if (frame["history127"].b) break;
      }
    }
    if (!frame["history127"].b) std::printf("    Mesh restore: %s\n", link.restore_status().c_str());
    CHECK(frame["history127"].b && payload == bytes && wall->mesh_filter()->mesh == original);
    if (!frame["history127"].b) return;
    CHECK(frame["prepare127"].b && frame["revision126"]["op"].str == "preview");
    CHECK(frame["guard127"].b);
    auto receipt = [&](const std::string &revision, const char *status = "applied", const char *phase = "") {
      JsonWriter w;
      w.obj().key("t").str("ll125_ack").key("v").integer(1).key("version").integer(1)
          .key("feature").str("history127").key("peer").str(frame["peer"].str)
          .key("scene").str(ws.token).key("session").str(frame["session"].str)
          .key("owner").str(std::to_string(wall->id)).key("revision").str(revision)
          .key("status").str(status).key("phase").str(phase).end();
      return w.out;
    };
    hub::mesh_review = request;
    CHECK(receiver.send(receipt("1")));
    CHECK(receiver.send(receipt("1", "prepared", "prepare")));
    tick();
    CHECK(!link.take_mesh_restore() && wall->mesh_filter()->mesh == original);
    const auto revision = frame["revision126"]["revision"].str;
    CHECK(receiver.send(receipt(revision)));  // A final ACK cannot authorize preparation.
    tick();
    CHECK(hub::mesh_review && wall->mesh_filter()->mesh == original);
    const auto recovery_dir = history_session::recovery_cache(request.cache, file);
    CHECK(fs::parent(recovery_dir) == fs::parent(request.cache));
    CHECK(recovery_dir != history_session::recovery_cache(request.cache + "-other", file));
    CHECK(recovery_dir != history_session::recovery_cache(request.cache, file + "-other"));
    if (drop_prepare) {
      receiver.close();
      now += 16;
      tick();
      CHECK(!link.restoring_mesh() && hub::mesh_review && wall->mesh_filter()->mesh == original);
      CHECK(!history_session::decision(recovery_dir, request.entry, false));
      hub::mesh_review.reset();
      link.stop();
      return;
    }
    CHECK(receiver.send(receipt(revision, "prepared")));  // No refusal support.
    CHECK(receiver.send(receipt(revision, "rejected", "final")));
    tick();
    CHECK(link.restoring_mesh() && wall->mesh_filter()->mesh == original);
    CHECK(receiver.send(receipt(revision, "prepared", "prepare")));
    for (int i = 0; i < 100 && wall->mesh_filter()->mesh == original; ++i) {
      tick();
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    CHECK(link.take_mesh_restore() && wall->mesh_filter()->mesh != original);
    CHECK(!link.take_mesh_restore());
    CHECK(receiver.read(line, payload, 1000));
    JsonParser final_parser{line.data(), line.data() + line.size()};
    const auto final = final_parser.value();
    CHECK(final["history127"].b && final["revision126"]["op"].str == "final" &&
          final["revision126"]["revision"].str == revision && payload == bytes);
    CHECK(hub::mesh_review && history_session::decision(recovery_dir, request.entry, false));
    CHECK(final["guard127"].b);
    if (refusal != Refusal::None) {
      const auto published = wall->mesh_filter()->mesh;
      CHECK(receiver.send(receipt(revision, "rejected", "prepare")));
      CHECK(receiver.send(receipt("1", "rejected", "final")));
      tick();
      CHECK(link.restoring_mesh() && wall->mesh_filter()->mesh == published);
      if (refusal == Refusal::Edited) wall->mesh_filter()->mesh = primitives::cube(7);
      if (refusal == Refusal::Saved) CHECK(save_scene(scene, file));
      const auto current = wall->mesh_filter()->mesh;
      CHECK(receiver.send(receipt(revision, "rejected", "final")));
      for (int i = 0; i < 200 && link.restoring_mesh(); ++i) {
        tick();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
      }
      CHECK(!link.restoring_mesh() && hub::mesh_review);
      const bool safe = refusal == Refusal::Clean;
      CHECK(wall->mesh_filter()->mesh == (safe ? original : current));
      CHECK(link.take_mesh_restore() == safe);
      CHECK(history_session::decision(recovery_dir, request.entry, false) == !safe);
      std::string retry;
      CHECK(LinkHistory(recovery_dir).read(request.entry.change, retry) && retry == bytes);
      link.stop();
      hub::mesh_review.reset();
      return;
    }
    if (!drop_final) {
      CHECK(receiver.send(receipt(revision)));
      for (int i = 0; i < 100 && link.restoring_mesh(); ++i) {
        tick();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
      }
      CHECK(!link.restoring_mesh() && !hub::mesh_review && !link.take_mesh_restore());
      CHECK(!history_session::decision(recovery_dir, request.entry, false));
      std::vector<LinkHistoryEntry> retired;
      CHECK(LinkHistory(recovery_dir).list(retired) && retired.empty());
      link.stop();
      return;
    }
    // The native receiver installs the final and disconnects before replying.
    // Its bytes already match the committed source. Never revert it on timeout.
    const auto committed = wall->mesh_filter()->mesh;
    receiver.close();
    now += 16;
    tick();
    CHECK(!link.restoring_mesh() && wall->mesh_filter()->mesh == committed && hub::mesh_review);
    LinkHistory pending(history_session::recovery_cache(request.cache, file));
    std::string recovery;
    CHECK(pending.read(request.entry.change, recovery) && recovery == bytes);
    link.stop();
    hub::mesh_review.reset();
    link.revision_context(storage, root, file, ws.token, 1);
    CHECK(hub::mesh_review && history_session::same_selection(hub::mesh_review->entry, request.entry));
    hub::mesh_review.reset();
  };
  test("Closed scene mesh history requests connected review and waits for the exact native receipt",
       [&] { connected_restore(false, false); });
  test("Disconnect during read-only restore preparation preserves both previous meshes",
       [&] { connected_restore(true, false); });
  test("Disconnect after native restore keeps the matching source and recoverable selection",
       [&] { connected_restore(false, true); });
  test("A bound final refusal restores the previous source and retains the selection",
       [&] { connected_restore(false, false, Refusal::Clean); });
  test("A late refusal cannot replace an edited source",
       [&] { connected_restore(false, false, Refusal::Edited); });
  test("A late refusal cannot replace a newly saved scene",
       [&] { connected_restore(false, false, Refusal::Saved); });
  test("A saved scene restores a deleted reference through the pinned closed scene host", [] {
    struct ScratchPrefs {
      std::string previous = std::getenv("BLENDITY_PREFS_DIR") ? std::getenv("BLENDITY_PREFS_DIR") : "";
      ~ScratchPrefs() { set_env("BLENDITY_PREFS_DIR", previous); }
    } prefs;
    const auto root = recovery_path(), local = recovery_path();
    set_env("BLENDITY_PREFS_DIR", local);
    const auto storage = fs::join(local, "ll126-revisions");
    const auto file = fs::join(root, "Assets/Scenes/room.scene");
    const std::string marker(32, 'a');
    std::string error;
    CHECK(project_files::create(root, error));
    CHECK(fs::make_dirs(file + ".ll125"));
    CHECK(fs::write_file(file + ".ll125/identity", marker));
    Scene scene;
    CHECK(save_scene(scene, file));
    artist126::revisionwire::Provider provider;
    const artist126::revisionwire::Context context{storage, root, file, marker, 1};
    CHECK(provider.open(context));
    if (!provider.current()) return;
    const auto scope = provider.scope();
    const auto key = artist126::syncsender::code(scope);
    const auto folder = fs::join(storage, "references-" + std::to_string(fnv1a(key.data(), key.size())));
    reference_apply::References bindings(scene);
    reference_recovery::Store store(bindings, folder);
    const link_identity::Target target{scope, "wall", "renderer", "panel"};
    const auto placement = reference_identity::identify("Unity", scope, target, reference_identity::Origin::Native, {});
    CHECK(placement.has_value());
    if (!placement) return;
    auto mesh = std::make_shared<Mesh>();
    mesh->positions = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}};
    mesh->corner_verts = {0, 1, 2};
    mesh->face_offsets = {0, 3};
    const reference_geometry::Geometry geometry{*placement, mesh};
    const ChangeRecord change{placement->placement, 1, "wall"};
    CHECK(bindings.apply(change, geometry) == RevisionResult::Applied);
    project_settings::Store settings;
    CHECK(store.confirm(reference_inventory::Result::Deleted, change, geometry, 2, settings, std::time(nullptr)));
    JsonWriter w;
    w.obj().key("scope").str(key).key("engine").str("Unity").key("object").str("wall")
        .key("component").str("renderer").key("asset").str("panel").key("id").str("0")
        .key("revision").str("2").key("content").str("reference-deleted").end();
    scene.reference_records.push_back(w.out);
    CHECK(save_scene(scene, file));
    std::string original, after;
    CHECK(fs::read_file(file, original));
    auto access = hub::closed_scene::select(local, file);
    CHECK(bool(access.references));
    RecoveryFrames f(access);
    f.frame();
    f.click("Deleted references");
    f.settle();
    CHECK(provider.current());
    CHECK(f.has("Restore reference") && !f.shell.target);
    CHECK(fs::write_file(file, original + "\n"));
    f.click("Restore reference");
    f.settle();
    CHECK(fs::read_file(file, after) && after == original + "\n");
    CHECK(fs::write_file(file, original));
    f.click("Refresh deleted references");
    f.settle();
    f.click("Restore reference");
    f.settle();
    CHECK(!f.shell.target);
    Scene restored;
    CHECK(load_scene(file, restored, error));
    CHECK(restored.object_count() == 1 && restored.reference_records.size() == 1);
    CHECK(!f.has("Restore reference"));
    const auto backups = project_files::history(root);
    CHECK(!backups.empty());
    CHECK(!backups.empty() && fs::read_file(backups.front(), after) && after == original);
    std::vector<reference_recovery::Entry> rows;
    CHECK(store.list(std::time(nullptr), rows) && rows.size() == 1);
    CHECK(provider.current());
  });
}
