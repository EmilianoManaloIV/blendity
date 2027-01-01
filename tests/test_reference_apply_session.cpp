// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/editor/reference_session.h"
#include "../src/scene/reference_exclusion.h"

#include "../src/core/project_files.h"
#include <chrono>
#include <ctime>
#include <thread>

namespace {
std::string encode_reference_bytes(const std::string &bytes)
{
  const std::string abc = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string result;
  unsigned bits = 0, n = 0;
  for (unsigned char byte : bytes) {
    bits = (bits << 8) | byte;
    n += 8;
    while (n >= 6) {
      n -= 6;
      result += abc[(bits >> n) & 63];
    }
  }
  if (n) result += abc[(bits << (6 - n)) & 63];
  while (result.size() % 4) result += '=';
  return result;
}

struct ReferenceFixture {
  Scene scene;
  reference_session::Session session;
  artist126::syncsender::Peer peer;
  std::string root, app = "Unity 6";
  bool current = true, changed = false;
  double now = 1;
  uint64_t revision = 0;

  explicit ReferenceFixture(const std::string &name)
  {
    root = fs::join(test_dir(), name + std::to_string(scene.serial));
    CHECK(fs::make_dirs(root));
    peer.scope = {"project", "branch", "room"};
    peer.binding = {"native", "room", "session1"};
  }

  Json poll()
  {
    const auto line = session.poll(scene, root, root, 7, peer, app, now,
                                   [&] { return std::optional<uint64_t>(++revision); }, [&] { return current; }, changed);
    if (line.empty()) return {};
    Json result;
    CHECK(ll125::parse_document(line, result) && result["t"].str == "referencePoll127");
    CHECK(result["project"].str == "project" && result["branch"].str == "branch" && result["scene"].str == "room");
    return result;
  }

  std::string packet(const Json &request, const std::string &doc, size_t offset)
  {
    JsonWriter w;
    w.obj().key("t").str("referenceChunk127").key("peer").str(request["peer"].str)
        .key("session").str(request["session"].str).key("request").str(request["request"].str)
        .key("offset").integer(int64_t(offset)).key("total").integer(int64_t(doc.size()))
        .key("data").str(encode_reference_bytes(doc.substr(offset, 2048))).end();
    CHECK(w.out.size() <= 4096);
    return w.out;
  }

  void deliver(const std::string &doc)
  {
    changed = false;
    now += 3;
    for (size_t offset = 0; offset < doc.size();) {
      const auto request = poll();
      CHECK(request.type == Json::Obj && request["offset"].num == double(offset));
      if (request.type != Json::Obj) return;
      for (int i = 0; i < 16 && offset < doc.size(); ++i, offset += 2048)
        CHECK(session.receive(7, packet(request, doc, offset)));
    }
    poll();  // Queue background parsing. Observe completion via the next granted request.
    for (int i = 0; i < 5000; ++i) {
      now += 3;
      if (poll().type == Json::Obj) {
        session.forget(7);
        return;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    CHECK(false);
  }
};

const std::string row127 = R"({"object":"wall","component":"mesh","asset":"mesh_cube","visible":true,"layers":["Walls"],"world":[1,0,0,0,0,1,0,0,0,0,1,0,2,3,4,1],"positions":[0,0,0,1,0,0,0,1,0],"triangles":[0,1,2]})";
const std::string doc127 = R"({"complete":false,"rows":[)" + row127 + "]}";
std::string packed_reference_page(uint32_t count, uint32_t vertices, bool more = false)
{
  std::string bytes = "BRF1";
  auto word = [&](uint32_t value) {
    for (unsigned shift = 0; shift != 32; shift += 8) bytes.push_back(char(value >> shift));
  };
  word(count);
  word(0);
  word(0);
  word(more ? 1 : 0);
  for (uint32_t i = 0; i < count; ++i) {
    auto row = row127.substr(0, row127.find(",\"positions\"")) + "}";
    row.replace(row.find("wall"), 4, "section" + std::to_string(i));
    word(uint32_t(row.size()));
    word(3 * vertices);
    word(3);
    bytes += row;
    bytes.append(12, '\0');
    word(0x3f800000);  // x = 1
    bytes.append(size_t(vertices - 2) * 12, '\0');
    word(0x41140000);  // y = 9.25
    word(0);
    word(0);
    word(1);
    word(vertices - 1);
  }
  return bytes;
}
}  // namespace

void tests_reference_apply_session()
{
  test("Saved engine references stay quiet across Undo and retry a rejected recovery write", [] {
    ReferenceFixture f("reference_saved");
    f.scene.path = fs::join(f.root, "room.scene");
    project_settings::Store settings;
    CHECK(settings.read(f.root) && settings.set("reference_deletion", "recover") && settings.write(f.root));
    // A file in place of the storage directory lets capture succeed but
    // forces deletion backup to fail without changing filesystem permissions.
    const auto storage = fs::join(f.root, "blocked");
    CHECK(fs::write_file(storage, "keep"));
    auto step = [&](Scene &scene) {
      const auto text = f.session.poll(scene, storage, f.root, 7, f.peer, f.app, f.now,
          [&] { return std::optional<uint64_t>(++f.revision); }, [&] { return f.current; }, f.changed, true);
      Json result;
      if (!text.empty()) CHECK(ll125::parse_document(text, result));
      return result;
    };
    auto deliver = [&](Scene &scene, const Json &grant, const std::string &data) {
      CHECK(grant["t"].str == "referencePoll127");
      CHECK(f.session.receive(7, f.packet(grant, data, 0)));
      for (int i = 0; i < 5000; ++i) {
        f.now += 3;
        const auto response = step(scene);
        if (response.type == Json::Obj) return response;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
      }
      CHECK(false);
      return Json{};
    };
    const auto first = step(f.scene);
    const auto receipt = deliver(f.scene, first, doc127);
    CHECK(receipt["t"].str == "savedAck1549" && receipt["request"].str == first["request"].str);
    CHECK(f.changed && f.scene.object_count() == 1);
    auto undo = f.scene.clone();
    undo->path = f.scene.path;
    CHECK(undo->serial != f.scene.serial);
    f.now += 60;
    CHECK(step(*undo).type == Json::Null && f.revision == 1);
    f.changed = false;
    const std::string signal = R"({"t":"saved1549"})";
    CHECK(f.session.receive(7, signal));
    const auto second = step(*undo);
    const auto noop = deliver(*undo, second, doc127);
    CHECK(!f.changed && noop["t"].str == "savedAck1549");
    CHECK(f.session.receive(7, signal));
    const auto pending = step(*undo);
    const std::string deleted = R"({"complete":false,"rows":[],"deleted":[{"object":"wall","component":"mesh","asset":"mesh_cube"}]})";
    CHECK(f.session.receive(7, f.packet(pending, deleted, 0)));
    CHECK(step(*undo).type == Json::Null);
    const auto reopened = step(f.scene);
    CHECK(reopened["t"].str == "referencePoll127" && reopened["request"].str != pending["request"].str);
    const auto retry = deliver(f.scene, reopened, deleted);
    CHECK(retry["t"].str == "referencePoll127" && !f.changed && f.scene.object_count() == 1);
    CHECK(fs::remove_file(storage) && fs::make_dirs(storage));
    const auto restored = deliver(f.scene, retry, deleted);
    CHECK(restored["t"].str == "savedAck1549" && f.changed && f.scene.object_count() == 0);
  });

  test("Live Link review saves only supported reference filters and refuses stale edits", [] {
    ReferenceFixture f("reference_panel");
    project_settings::Store initial;
    CHECK(initial.read(f.root) && initial.set("reference_collection", "Studio") && initial.write(f.root));
    const auto pending = f.poll();
    ui::Context u;
    Image image;
    image.resize(600, 800);
    u.record_buttons = true;
    bool saved = false;
    double time = 0;
    auto frame = [&](ui::Input input) {
      u.in = input;
      u.begin_frame(&image, time += 0.02);
      ui::Layout layout{{0, 0, 600, 800}};
      CHECK(!f.session.draw(u, layout, f.scene, f.root, f.root, f.peer.scope, [&] { return f.current; }, &saved));
      u.end_frame();
    };
    auto control = [&](const std::string &label) {
      for (const auto &item : u.controls)
        if (item.label == label) return item.r;
      return Recti{};
    };
    auto click = [&](const std::string &label) {
      frame({});
      const auto r = control(label);
      CHECK(!r.empty());
      if (r.empty()) return;
      ui::Input input{};
      input.mx = r.x + r.w / 2;
      input.my = r.y + r.h / 2;
      input.pressed[0] = input.down[0] = true;
      frame(input);
      input = {};
      input.mx = r.x + r.w / 2;
      input.my = r.y + r.h / 2;
      input.released[0] = true;
      frame(input);
    };
    auto replace = [&](const std::string &label, const std::string &value) {
      click(label);
      ui::Input input{};
      input.key_mods[platform::KEY_A] = platform::MOD_CTRL;
      input.key_pressed[platform::KEY_A] = true;
      frame(input);
      input = {};
      input.text = value;
      frame(input);
    };
    click("Review Unity References");
    CHECK(control("Collection").empty() && !control("Prefab").empty());
    replace("Layer", "Walls");
    replace("Visibility", "visible");
    click("Remove and back up");
    click("Review first");
    replace("Recovery days", "31");
    click("Save Reference Settings");
    CHECK(saved);
    project_settings::Store disk;
    CHECK(disk.read(f.root));
    CHECK(disk.get("reference_layer") == "Walls" && disk.get("reference_visibility") == "visible");
    CHECK(disk.get("reference_deletion") == "review");
    CHECK(disk.get("reference_retention_days") == "31" && disk.get("reference_collection") == "Studio");
    CHECK(f.session.receive(7, f.packet(pending, doc127, 0)));
    f.now += 3;
    CHECK(f.poll().type == Json::Obj);
    CHECK(disk.set("reference_layer", "External") && disk.write(f.root));
    replace("Layer", "Stale");
    click("Save Reference Settings");
    CHECK(!saved && disk.read(f.root) && disk.get("reference_layer") == "External");
    click("Review Unity References");
    f.current = false;
    click("Save Reference Settings");
    CHECK(!saved);
    f.current = true;
    f.peer.binding.session = "replacement";
    CHECK(f.poll().type == Json::Obj);
    frame({});
    CHECK(control("Save Reference Settings").empty());
    click("Review Unity References");
    f.session.forget(7);
    frame({});
    CHECK(control("Save Reference Settings").empty());
  });

  test("Old inventories cannot undo a newer visibility change after scene reload", [] {
    ReferenceFixture f("reference_visibility");
    f.deliver(doc127);
    if (f.scene.roots.empty()) { CHECK(false); return; }
    const auto id = f.scene.roots.front()->id;
    project_settings::Store settings;
    CHECK(settings.read(f.root));
    for (bool hide : {true, false}) {
      CHECK(hide ? settings.set("reference_layer", "Floor") : settings.reset("reference_layer"));
      CHECK(settings.write(f.root));
      f.revision += 10;
      f.deliver(doc127);
      CHECK(f.changed && f.scene.find(id) && f.scene.find(id)->active == !hide);
      std::string error;
      CHECK(load_scene_text(save_scene_text(f.scene), f.scene, error));
      CHECK(hide ? settings.reset("reference_layer") : settings.set("reference_layer", "Floor"));
      CHECK(settings.write(f.root));
      f.revision -= 4;
      f.deliver(doc127);
      CHECK(!f.changed && f.scene.find(id) && f.scene.find(id)->active == !hide);
    }
  });

  test("Reference intake requires the active paired request and exact chunk order", [] {
    ReferenceFixture f("reference_auth");
    f.current = false;
    CHECK(f.poll().type == Json::Null);
    f.current = true;
    const auto request = f.poll();
    const auto line = f.packet(request, doc127, 0);
    CHECK(f.session.receive(99, line));
    f.peer.binding.session = "session2";
    const auto fresh = f.poll();
    CHECK(fresh["request"].str != request["request"].str);
    CHECK(f.session.receive(7, line));
    CHECK(f.poll().type == Json::Null);
    CHECK(f.session.receive(7, f.packet(fresh, doc127, 1)));
    CHECK(!f.changed && !f.scene.object_count());
    f.deliver(doc127);
    CHECK(f.changed && f.scene.object_count() == 1);
  });

  test("R7 failed save or discard leaves the saved recovery action retryable and one-shot", [] {
    using Status = reference_recovery::State;
    for (const std::string policy : {"recover", "review", "keep"}) {
      ReferenceFixture f("reference_discard_" + policy);
      project_settings::Store settings;
      CHECK(settings.read(f.root) && settings.set("reference_deletion", policy) && settings.write(f.root));
      f.deliver(doc127);
      f.deliver(R"({"complete":false,"rows":[],"deleted":[{"object":"wall","component":"mesh","asset":"mesh_cube"}]})");
      CHECK(f.changed);
      const auto file = fs::join(f.root, "saved.scene");
      CHECK(save_scene(f.scene, file));
      const auto before = policy == "recover" ? Status::Recoverable :
                          policy == "review" ? Status::Review : Status::Missing;
      const auto after = policy == "recover" ? Status::Missing : Status::Recoverable;
      reference_recovery::Entry selected;
      auto inspect = [&](Status expected) {
        bool changed = false;
        const bool ok = reference_session::visit(f.scene, f.root, f.peer.scope,
            [&](reference_recovery::Store &store, const reference_session::Size &) {
              std::vector<reference_recovery::Entry> entries;
              if (!store.list(uint64_t(std::time(nullptr)), entries) || entries.size() != 1) return false;
              selected = entries.front();
              return selected.state == expected;
            }, changed);
        return ok && !changed;
      };
      CHECK(inspect(before));
      const auto original = selected;
      auto action = [&](const std::string &verb) {
        bool changed = false;
        const std::vector<std::string> args{"livelink", "references", verb, original.placement,
                                            std::to_string(original.revision)};
        return f.session.command(f.scene, f.root, f.root, f.peer.scope, args, changed) && changed;
      };
      std::string error;
      if (policy == "review") {
        CHECK(action("keep") && inspect(Status::Missing));
        CHECK(load_scene(file, f.scene, error) && inspect(Status::Review));
      }
      const auto verb = policy == "recover" ? "restore" : "remove";
      CHECK(action(verb) && inspect(after));
      // A directory is not a replaceable scene file. Discard the unsaved edit after publication fails.
      CHECK(!project_files::replace_scene(f.root, save_scene_text(f.scene)));
      CHECK(load_scene(file, f.scene, error) && inspect(before));
      CHECK(selected.revision == original.revision && selected.expires == original.expires);
      CHECK(action(verb) && inspect(after));
      CHECK(save_scene(f.scene, file) && load_scene(file, f.scene, error) && inspect(after));
      CHECK(!action(verb));
      if (after == Status::Recoverable) CHECK(action("restore"));
      CHECK(!action("restore"));
      CHECK(f.scene.object_count() == 1 && reference_exclusion::excluded(*f.scene.roots.front()));
    }
  });

  test("A second poll continues large reference rows and reload keeps the same object", [] {
    ReferenceFixture f("reference_reload");
    f.deliver(std::string(34000, ' ') + doc127);
    CHECK(f.changed && f.scene.object_count() == 1 && f.scene.reference_records.size() == 1);
    if (f.scene.roots.empty()) return;
    const auto id = f.scene.roots.front()->id;
    CHECK(reference_exclusion::excluded(*f.scene.roots.front()));
    std::string error;
    CHECK(load_scene_text(save_scene_text(f.scene), f.scene, error));
    f.peer.binding.session = "reconnect";
    f.deliver(doc127);
    CHECK(!f.changed && f.scene.object_count() == 1 && f.scene.find(id));
    auto moved = doc127;
    moved.replace(moved.find("2,3,4"), 5, "8,3,4");
    f.deliver(moved);
    CHECK(f.changed && f.scene.find(id) && f.scene.find(id)->world_position().x == 8);
    const uint64_t latest = f.revision;
    f.revision = 0;
    f.deliver(doc127);
    CHECK(!f.changed && f.scene.find(id) && f.scene.find(id)->world_position().x == 8);
    f.revision = latest;
    f.deliver(R"({"complete":true,"rows":[{},)" + row127 + "]}");
    CHECK(!f.changed && f.scene.find(id));
    f.deliver(R"({"complete":false,"rows":[]})");
    CHECK(!f.changed && f.scene.find(id));
  });

  test("Duplicate and Delete protect engine references and their parents without freezing other placements", [] {
    for (bool blender : {false, true}) {
      ReferenceFixture f("reference_keys");
      auto second = row127;
      second.replace(second.find("wall"), 4, "window");
      f.deliver(R"({"complete":false,"rows":[)" + row127 + "," + second + "]}");
      CHECK(f.scene.object_count() == 2 && f.scene.reference_records.size() == 2);
      if (f.scene.roots.size() != 2) return;
      const auto wall = f.scene.roots[0]->id, window = f.scene.roots[1]->id;
      Editor ed;
      ed.init_headless(1000, 700);
      std::string error;
      CHECK(load_scene_text(save_scene_text(f.scene), ed.scene(), error));
      ed.command(blender ? "keymap Blender" : "keymap Unity");
      ed.select_object(wall);
      ed.commit_change("Receive references");
      ed.step_frame_headless();
      const auto rect = ed.scene_view_rect();
      platform::Event move{};
      move.type = platform::EventType::MouseMove;
      move.x = rect.x + rect.w / 2;
      move.y = rect.y + rect.h / 2;
      ed.step_frame_headless({move});
      auto press = [&](int key, int mods = 0) {
        platform::Event e{};
        e.type = platform::EventType::KeyDown;
        e.key = key;
        e.mods = mods;
        ed.step_frame_headless({e});
        e.type = platform::EventType::KeyUp;
        e.mods = 0;
        ed.step_frame_headless({e});
      };
      auto duplicate = [&] { press(platform::KEY_D, blender ? platform::MOD_SHIFT : platform::MOD_CTRL); };
      auto &scene = ed.scene();
      auto *parent = scene.create("Parent");
      const auto parent_id = parent->id;
      const auto records = scene.reference_records;
      for (const auto id : {wall, parent_id}) {
        if (id == parent_id) scene.set_parent(scene.find(wall), parent);
        ed.select_object(id);
        duplicate();
        CHECK(scene.object_count() == 3 && ed.active_object_for_test() == scene.find(id));
        ed.select_object(id);
        press(platform::KEY_DELETE);
        CHECK(scene.object_count() == 3 && scene.find(wall) && scene.find(parent_id));
        CHECK(scene.reference_records == records && ed.active_object_for_test() == scene.find(id));
        if (!scene.find(wall) || !scene.find(parent_id)) return;
      }
      scene.set_parent(scene.find(wall), nullptr);
      // Positive controls prove these events actually reach both editor commands.
      ed.select_object(parent_id);
      duplicate();
      CHECK(scene.object_count() == 4);
      press(platform::KEY_DELETE);
      CHECK(scene.object_count() == 3 && scene.find(parent_id));
      CHECK(load_scene_text(save_scene_text(scene), f.scene, error));
      f.peer.binding.session = "reconnected";
      second.replace(second.find("2,3,4"), 5, "9,3,4");
      f.deliver(R"({"complete":false,"rows":[)" + second + "]}");
      CHECK(f.changed && f.scene.find(window) && f.scene.find(window)->world_position().x == 9);
      CHECK(f.scene.find(wall) && reference_exclusion::excluded(*f.scene.find(wall)));
      CHECK(f.scene.object_count() == 3 && f.scene.reference_records.size() == 2);
      ed.command("keymap Unity");
    }
  });

  test("Older missing or ambiguous markers retain their checkpoint while healthy references update", [] {
    for (bool duplicate : {false, true}) {
      ReferenceFixture f("reference_legacy");
      auto second = row127;
      second.replace(second.find("wall"), 4, "window");
      f.deliver(R"({"complete":false,"rows":[)" + row127 + "," + second + "]}");
      CHECK(f.scene.roots.size() == 2 && f.scene.reference_records.size() == 2);
      if (f.scene.roots.size() != 2 || f.scene.reference_records.size() != 2) return;
      auto *wall = f.scene.roots.front();
      const auto window = f.scene.roots.back()->id;
      const auto checkpoint = f.scene.reference_records.front();
      if (duplicate) f.scene.duplicate(wall);
      else f.scene.destroy(wall);
      const auto count = f.scene.object_count();
      std::string error;
      CHECK(load_scene_text(save_scene_text(f.scene), f.scene, error));
      second.replace(second.find("2,3,4"), 5, "8,3,4");
      f.deliver(R"({"complete":false,"rows":[)" + row127 + "," + second + "]}");
      CHECK(f.changed && f.scene.find(window) && f.scene.find(window)->world_position().x == 8);
      CHECK(f.scene.object_count() == count && f.scene.reference_records.size() == 2);
      const auto &saved = f.scene.reference_records;
      CHECK(std::find(saved.begin(), saved.end(), checkpoint) != saved.end());
      bool changed = false;
      CHECK(!reference_session::visit(f.scene, f.root, f.peer.scope,
          [](reference_recovery::Store &, const reference_session::Size &) { return true; }, changed));
      CHECK(!changed);
    }
  });

  test("Project filtering hides a placement and explicit deletion offers one recovery copy", [] {
    ReferenceFixture f("reference_recovery");
    f.deliver(doc127);
    if (f.scene.roots.empty()) { CHECK(false); return; }
    auto *object = f.scene.roots.front();
    project_settings::Store settings;
    CHECK(settings.read(f.root) && settings.set("reference_layer", "Floor") && settings.write(f.root));
    f.deliver(doc127);
    CHECK(f.changed && !object->active && f.scene.object_count() == 1);
    CHECK(settings.reset("reference_layer") && settings.write(f.root));
    f.deliver(doc127);
    CHECK(f.changed && object->active && f.scene.roots.front() == object);
    f.deliver(R"({"complete":false,"rows":[],"deleted":[{"object":"wall","component":"mesh","asset":"mesh_cube"}]})");
    CHECK(f.changed && f.scene.object_count() == 0);
    std::string error;
    CHECK(load_scene_text(save_scene_text(f.scene), f.scene, error));
    bool changed = false;
    CHECK(reference_session::visit(f.scene, f.root, f.peer.scope, [&](reference_recovery::Store &store,
                                                                    const reference_session::Size &size) {
      const auto now = uint64_t(std::time(nullptr));
      std::vector<reference_recovery::Entry> entries;
      if (!store.list(now, entries) || entries.size() != 1 || !size(entries.front()).value_or(0)) return false;
      return store.restore(entries.front(), now) && !store.restore(entries.front(), now);
    }, changed));
    CHECK(changed && f.scene.object_count() == 1 && reference_exclusion::excluded(*f.scene.roots.front()));
    f.deliver(doc127);
    CHECK(f.changed && f.scene.object_count() == 1);
  });

  test("Unity transfers one large reference and many smaller placements across the old eight MiB limit", [] {
    for (uint32_t count : {1u, 24u}) {
      ReferenceFixture f("large_unity_page");
      const uint32_t vertices = 720000 / count;
      const auto page = packed_reference_page(count, vertices);
      CHECK(page.size() > (8u << 20));
      f.deliver(page);
      CHECK(f.changed && f.scene.object_count() == count);
      for (const auto *object : f.scene.roots) {
        CHECK(reference_exclusion::excluded(*object));
        CHECK(object->world_position().x == 2 && object->world_position().y == 3 && object->world_position().z == 4);
        const auto *filter = object->get<MeshFilter>();
        CHECK(filter && filter->mesh && filter->mesh->positions.size() == vertices);
        if (!filter || !filter->mesh || filter->mesh->positions.size() != vertices) continue;
        CHECK(filter->mesh->positions.back().y == 9.25f && filter->mesh->corner_verts.back() == vertices - 1);
      }
    }
  });

  test("A failed Unity reference transfer preserves previous placements and retry does not duplicate them", [] {
    ReferenceFixture f("partial_unity_page");
    f.deliver(doc127);
    if (f.scene.roots.empty()) { CHECK(false); return; }
    auto *original = f.scene.roots.front();
    auto page = packed_reference_page(2, 400, true);
    const auto request = f.poll();
    CHECK(request["packed127"].num == 1);
    CHECK(f.session.receive(7, f.packet(request, page, 0)));
    f.now += 11;
    CHECK(f.poll().type == Json::Null);
    CHECK(f.scene.object_count() == 1 && f.scene.roots.front() == original);
    f.deliver(page.substr(0, page.size() - 1));
    CHECK(!f.changed && f.scene.object_count() == 1);
    f.deliver(page);
    CHECK(f.changed && f.scene.object_count() == 3);
    f.deliver(page);
    CHECK(!f.changed && f.scene.object_count() == 3 && f.scene.roots.front() == original);
  });

  test("Two chairs from one prefab stay separate, with one neutral mesh and a stable root each", [] {
    ReferenceFixture f("reference_group");
    auto part = [](std::string group, std::string child, int count, bool mirror) {
      auto value = row127;
      value.replace(value.find("wall"), 4, child);
      if (mirror) value.replace(value.find("\"world\":[1"), 10, "\"world\":[-1");
      value.pop_back();
      return value + R"(,"name":"Office Chair","group":")" + group +
          R"(","groupWorld":[1,0,0,0,0,1,0,0,0,0,1,0,1,0,0,1],"groupCount":)" + std::to_string(count) + "}";
    };
    auto send = [&](const std::string &rows) { f.deliver(R"({"complete":false,"rows":[)" + rows + "]}"); };
    auto seat = part("chair1", "wall", 2, false);
    seat.insert(1, R"("retired":[{"object":"lower","component":"mesh"}],)");
    const auto back = part("chair1", "wood", 2, true);
    const auto other = part("chair2", "seat", 1, false);
    f.deliver(doc127);  // previously imported per renderer
    send(seat);
    CHECK(!f.changed && f.scene.object_count() == 1);
    send(seat + "," + other);
    CHECK(f.changed && f.scene.object_count() == 2);  // intact first copy, second chair imported
    auto lower = row127;
    lower.replace(lower.find("wall"), 4, "lower");
    send(lower);
    CHECK(f.changed && f.scene.object_count() == 3);
    send(seat + "," + back + "," + other);
    CHECK(f.changed && f.scene.object_count() == 2);
    if (f.scene.roots.size() != 2) return;
    uint64_t id = 0;
    for (auto *g : f.scene.roots) {
      CHECK(g->name == "Office Chair" && reference_exclusion::excluded(*g));
      CHECK(g->components.size() == 3 && g->children.empty() && g->world_position().x == 1);
      auto mesh = g->mesh_filter()->mesh;
      CHECK(mesh && mesh->name == "Office Chair");
      if (!mesh || mesh->positions.size() != 6) continue;
      id = g->id;
      CHECK(mesh->positions[0].x == 1 && mesh->positions[4].x == 0);
      CHECK(mesh->corner_verts.size() == 6 && mesh->corner_verts[4] == 5 && mesh->corner_verts[5] == 4);
    }
    CHECK(id != 0);
    if (!id) return;
    f.scene.find(id)->name = "Upstairs chair";
    std::string error;
    CHECK(load_scene_text(save_scene_text(f.scene), f.scene, error));
    f.peer.binding.session = "reconnect";
    send(other + "," + back + "," + seat);
    CHECK(!f.changed && f.scene.find(id) && f.scene.object_count() == 2);
    f.deliver(doc127);
    CHECK(!f.changed && f.scene.object_count() == 2);
    send(seat);
    CHECK(!f.changed && f.scene.object_count() == 2);
    auto updated = part("chair1", "wall", 1, false);
    updated.replace(updated.find("Office Chair"), 12, "Visitor Chair");
    send(updated);
    auto *chair = f.scene.find(id);
    CHECK(f.changed && chair && chair->name == "Upstairs chair" && f.scene.object_count() == 2);
    if (chair) {
      auto mesh = chair->mesh_filter()->mesh;
      CHECK(mesh && mesh->positions.size() == 3 && mesh->name == "Visitor Chair");
    }
    f.deliver(R"({"complete":false,"rows":[],"deleted":[{"object":"chair1","component":"instance1544","asset":"chair1"}]})");
    CHECK(f.changed && !f.scene.find(id) && f.scene.object_count() == 1);
  });

  test("Engine object names follow the source unless renamed locally", [] {
    ReferenceFixture f("reference_names");
    auto named = [](const std::string &name) {
      return R"({"complete":false,"rows":[{"name":")" + name + "\"," + row127.substr(1) + "]}";
    };
    f.deliver(named("Wall"));
    CHECK(f.scene.roots.size() == 1);
    if (f.scene.roots.empty()) return;
    auto *g = f.scene.roots.front();
    CHECK(g->name == "Wall" && g->mesh_filter()->mesh->name == "Wall");
    f.deliver(named("Stone"));
    CHECK(g->name == "Stone" && g->mesh_filter()->mesh->name == "Stone");
    g->name = "Mine";
    f.deliver(named("Brick"));
    CHECK(g->name == "Mine" && g->mesh_filter()->mesh->name == "Brick");
    f.deliver(named("Brick"));
    CHECK(!f.changed && f.scene.object_count() == 1);
  });

  test("Godot scenes, Unreal actors and Blender collections keep one root across replays", [] {
    for (const std::string engine : {"Godot", "Unreal", "Blender"}) {
      ReferenceFixture f("reference_" + engine);
      f.app = engine;
      auto legacy = row127;
      if (engine == "Unreal") legacy.replace(legacy.find("\"mesh\""), 6, "\"root\"");
      if (engine != "Blender") f.deliver(R"({"complete":false,"rows":[)" + legacy + "]}");
      auto part = [](const std::string &component) {
        auto row = row127;
        row.replace(row.find("\"mesh\""), 6, "\"" + component + "\"");
        row.pop_back();
        return row + R"(,"name":"Hall","group":"wall","groupCount":2,"groupWorld":[1,0,0,0,0,1,0,0,0,0,1,0,1,0,0,1]})";
      };
      const auto group = R"({"complete":false,"rows":[)" + part("part0") + "," + part("part1") + "]}";
      f.deliver(group);
      CHECK(f.changed && f.scene.object_count() == 1);
      if (f.scene.roots.empty()) continue;
      const auto *g = f.scene.roots.front();
      CHECK(g->name == "Hall" && g->mesh_filter()->mesh->positions.size() == 6 && g->world_position().x == 1);
      f.deliver(group);
      CHECK(!f.changed && f.scene.object_count() == 1 && g == f.scene.roots.front());
      if (engine != "Blender") {
        f.deliver(R"({"complete":true,"rows":[)" + legacy + "]}");
        CHECK(!f.changed && f.scene.object_count() == 1 && g == f.scene.roots.front());
      }
      f.deliver(R"({"complete":false,"rows":[],"deleted":[{"object":"wall","component":"instance1544","asset":"wall"}]})");
      CHECK(f.changed && f.scene.object_count() == 0);
    }
  });
}
