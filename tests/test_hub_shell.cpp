// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/editor/hub_appearance.h"
#include "../src/core/json.h"
#include <ctime>
#include "../src/editor/hub_shell_recovery.h"
#include "../src/editor/hub_open.h"
#include "../src/editor/hub_shell.h"

namespace {

struct HubFrames {
  hub::Shell shell;
  ui::Context u;
  Image image;
  hub::Section drawn = hub::Section::Learn;
  bool extra = false;

  HubFrames() {
    image.resize(900, 600);
    u.record_buttons = true;
    u.font.load_system_ui_font(13.0f);
  }

  bool frame(std::vector<platform::Event> events = {}) {
    return shell.frame(u, image, events, [&](hub::Page &p) {
      drawn = p.section;
      if (p.ui.button(p.layout.row(), "Open project")) p.open({"chosen", "", 0});
      extra = p.advanced_toggle();
      if (extra) p.ui.button(p.layout.row(), "Choose version");
    });
  }

  void key(int code) {
    platform::Event e;
    e.type = platform::EventType::KeyDown;
    e.key = code;
    frame({e});
    e.type = platform::EventType::KeyUp;
    frame({e});
  }

  void click(Recti r) {
    platform::Event e;
    e.type = platform::EventType::MouseDown;
    e.x = r.x + r.w / 2;
    e.y = r.y + r.h / 2;
    frame({e});
    e.type = platform::EventType::MouseUp;
    frame({e});
  }
};

}  // namespace

void run_hub_shell_tests() {
  test("Hub appearance retains normal bounds and zoom, fits disconnected displays and resets safely", [] {
    hub::Appearance a;
    a.x = 2010; a.y = 170; a.width = 1300; a.height = 800; a.maximized = true; a.percent = 175;
    auto b = hub::Appearance::decode(a.encode());
    CHECK(b.placed && b.maximized && b.percent == 175 && b.width == 1300 && b.height == 800);
    b.fit({{0,0,1920,1080},{1920,0,1920,1080}});
    CHECK(b.x == 2010 && b.y == 170);
    b.fit({{0,0,1024,768}});
    CHECK(b.x > 0 && b.y > 0 && b.width+b.x < 1024 && b.height+b.y < 768);
    CHECK(b.scale(1,1600,900) == 1.75f && b.scale(1,640,400) <= 1.3f);
    CHECK(!hub::Appearance::decode("hub1 1 2 1000 700 999 1").placed);
    CHECK(!hub::Appearance::decode("hub1 1 2 1000 700 75 1 trailing").placed);
    CHECK(hub::Appearance{}.scale(1.25f,1200,800) == 1.25f);
  });
  test("Hub opens Projects and all eight labeled destinations without opening a project", [] {
    HubFrames f;
    f.frame();
    CHECK(f.drawn == hub::Section::Projects);
    const char *names[] = {"Projects", "New Project", "GitHub", "Live Link", "Recovery", "Installations", "Settings", "Learn"};
    int i = 0;
    for (const char *name : names) {
      const Recti r = f.u.button_rects[name];
      CHECK(r.w >= f.u.font.text_width(name) + f.u.row_h());
      CHECK(r.y >= 0 && r.bottom() <= f.image.height);
      f.click(r);
      CHECK(int(f.drawn) == i);
      CHECK(!f.shell.target && !f.shell.result);
      ++i;
    }
    f.shell.navigate(hub::Section(99));
    CHECK(f.shell.section == hub::Section::Learn);
    platform::Event quit;
    quit.type = platform::EventType::Quit;
    CHECK(!f.frame({quit}));
    CHECK(!f.shell.result && !f.shell.target);
  });

  test("Hub F6 moves between navigation and actions and Advanced settings stay with their section", [] {
    HubFrames f;
    f.frame();
    f.key(platform::KEY_F6);
    CHECK(f.u.focus_rect() == f.u.button_rects["Projects"]);
    f.key(platform::KEY_TAB);
    CHECK(f.u.focus_rect() == f.u.button_rects["New Project"]);
    f.key(platform::KEY_ENTER);
    CHECK(f.drawn == hub::Section::NewProject);
    f.key(platform::KEY_F6);
    const Recti action = f.u.button_rects["Open project"];
    CHECK(f.u.focus_rect() == action);
    CHECK(!f.extra);
    f.key(platform::KEY_TAB);
    f.key(platform::KEY_ENTER);
    CHECK(f.extra && f.u.button_rects.count("Choose version"));
    CHECK(f.u.button_rects["Open project"] == action);
    f.click(f.u.button_rects["Projects"]);
    CHECK(!f.extra);
    f.click(f.u.button_rects["New Project"]);
    CHECK(f.extra);
    CHECK(!f.shell.target);
  });

  test("Hub compact picker keeps the active section and scaled actions readable", [] {
    HubFrames f;
    f.frame();
    f.click(f.u.button_rects["Installations"]);
    const int normal = f.u.button_rects["Open project"].h;
    f.image.resize(480, 360);
    f.u.scale = 2;
    f.u.font.set_pixel_height(26);
    f.frame();
    CHECK(f.drawn == hub::Section::Installations);
    CHECK(!f.u.controls.empty());
    if (f.u.controls.empty()) return;
    const auto picker = f.u.controls.front();
    CHECK(std::string(picker.kind) == "combo" && picker.label == "Installations");
    CHECK(picker.r.w - picker.r.h >= f.u.font.text_width(picker.label));
    const auto action = f.u.button_rects["Open project"];
    CHECK(action.h > normal && action.y >= picker.r.bottom() && action.right() <= f.image.width);
    const auto &t = f.u.theme;
    for (auto bg : {t.button, t.button_active, t.button_hover, t.tabbar, t.panel})
      CHECK(ui::contrast_ratio(t.text_bright, bg) >= 4.5);
    f.key(platform::KEY_F6);
    f.key(platform::KEY_ENTER);
    CHECK(f.u.any_popup_open());
    f.key(platform::KEY_DOWN);
    f.key(platform::KEY_ENTER);
    CHECK(f.drawn == hub::Section::Settings && !f.u.any_popup_open());
    f.shell.request.scale = 2;
    f.shell.request.layout = "Learning";
    f.click(action);
    CHECK(f.shell.target && f.shell.target->project == "chosen" && f.shell.target->scale == 2);
    CHECK(f.shell.target && f.shell.target->layout == "Learning");
    CHECK(!f.shell.result);
  });
  test("Hub keeps failed selections open and carries the same scene through recovery and version choice", [] {
    using namespace startup;
    hub::Shell shell;
    shell.target = Request{"project", "room", 2};
    shell.resolve({});
    CHECK(!shell.target && !shell.result && shell.section == hub::Section::Projects);
    shell.target = Request{"project", "room", 2};
    shell.resolve({{Action::Error, {}, {}}, Prompt::None, "Missing project"});
    CHECK(shell.error == "Missing project" && !shell.result && !shell.target);
    shell.target = Request{"", "room", 2};
    shell.resolve({{Action::Cancel, "", "room"}, Prompt::Recovery, {}});
    CHECK(shell.section == hub::Section::Recovery && shell.request.scene == "room" && shell.error.empty());
    shell.target = shell.request;
    shell.resolve({{Action::Cancel, "found", "room"}, Prompt::Installations, {}});
    CHECK(shell.section == hub::Section::Installations && shell.request.project == "found");
    CHECK(shell.request.scale == 2 && shell.request.scene == "room" && !shell.result);
    shell.target = shell.request;
    shell.resolve({{Action::Open, "found", "room"}, Prompt::None, {}});
    CHECK(shell.result && shell.result->action == Action::Open && shell.result->scene == "room");
  });

  test("Hub pins a closed scene without claiming its live revision registry", [] {
    namespace disk = std::filesystem;
    const auto base = disk::absolute(disk::u8path(test_dir())) / ("hub-closed-scene-" + std::to_string(std::random_device{}()));
    const auto root = (base / "project").u8string();
    const auto prefs = (base / "preferences").u8string();
    const auto storage = fs::join(prefs, "ll126-revisions");
    const auto file = fs::join(root, "Assets/Scenes/Room.scene");
    std::string error;
    CHECK(project_files::create(root, error));
    Scene scene;
    CHECK(save_scene(scene, file));
    ll125::Workspace ws;
    ws.scope(root, file, 1);
    CHECK(ws.enable_identity());
    artist126::revisionwire::Provider live;
    CHECK(live.open({storage, root, file, ws.token, 1}));
    const auto code = artist126::syncsender::code(live.scope());
    const auto name = "references-" + std::to_string(fnv1a(code.data(), code.size()));
    const auto cache = fs::join(storage, name);
    const link_identity::Target target{live.scope(), "wall", "renderer", "panel"};
    const auto placement = reference_identity::identify("Unity", live.scope(), target,
                                                        reference_identity::Origin::Native, Mat4{});
    CHECK(placement);
    if (!placement) return;
    auto mesh = std::make_shared<Mesh>();
    mesh->positions = {{0, 0, 0}, {2, 0, 0}, {0, 1, 0}};
    mesh->corner_verts = {0, 1, 2};
    mesh->face_offsets = {0, 3};
    reference_apply::References refs(scene);
    const reference_geometry::Geometry geometry{*placement, mesh};
    const ChangeRecord source{placement->placement, 1, "panel-triangle"};
    CHECK(refs.apply(source, geometry) == RevisionResult::Applied);
    reference_recovery::Store store(refs, cache);
    project_settings::Store settings;
    const auto deletion = std::time(nullptr);
    CHECK(store.confirm(reference_inventory::Result::Deleted, source, geometry, 2, settings, deletion));
    JsonWriter row;
    row.obj().key("scope").str(code).key("engine").str("Unity").key("object").str("wall")
        .key("component").str("renderer").key("asset").str("panel").key("id").str("0")
        .key("revision").str("2").key("content").str("reference-deleted")
        .key("previous").str("1").key("prior").str(source.content_id);
    scene.reference_records.push_back(row.end().out);
    CHECK(save_scene(scene, file));
    auto access = hub::closed_scene::select(prefs, file);
    CHECK(access.cache == history_session::cache(prefs, disk::canonical(disk::u8path(root)).u8string()));
    CHECK(!access.mesh && access.references);
    if (!access.references) return;
    bool seen = false;
    auto inspect = [&](reference_recovery::Store &, const hub::RecoveryAccess::Size &size) {
      seen = true;
      return bool(size);
    };
    CHECK(access.references(inspect));
    CHECK(seen && live.current());

    // Two valid R7 files with identical placement, revision, expiry and length.
    // The second triangle is wider. The reviewed row must not restore it.
    Scene other;
    reference_apply::References other_refs(other);
    const auto other_cache = (base / "other").u8string();
    reference_recovery::Store other_store(other_refs, other_cache);
    auto wider = std::make_shared<Mesh>(*mesh);
    wider->positions[1].x = 4;
    const reference_geometry::Geometry replacement{*placement, wider};
    CHECK(other_refs.apply(source, replacement) == RevisionResult::Applied);
    CHECK(other_store.confirm(reference_inventory::Result::Deleted, source, replacement, 2, settings, deletion));
    std::vector<reference_recovery::Entry> listed;
    CHECK(access.references([&](reference_recovery::Store &staged, const hub::RecoveryAccess::Size &) {
      return staged.list(deletion, listed);
    }));
    CHECK(listed.size() == 1);
    if (listed.size() != 1) return;
    const auto entries = fs::list(cache);
    CHECK(entries.size() == 1);
    if (entries.size() != 1) return;
    const auto copy = fs::join(cache, entries.front().name);
    std::string a, b, original, after;
    CHECK(fs::read_file(copy, a) && fs::read_file(fs::join(other_cache, entries.front().name), b));
    CHECK(a.size() == b.size() && a != b);
    CHECK(fs::read_file(file, original));
    CHECK(project_files::replace_scene(copy, b));
    bool staged_ok = false;
    CHECK(!access.references([&](reference_recovery::Store &staged, const hub::RecoveryAccess::Size &size) {
      staged_ok = size(listed.front()) == a.size() && staged.restore(listed.front(), deletion);
      return staged_ok;
    }));
    CHECK(staged_ok && fs::read_file(file, after) && original == after);
    CHECK(project_files::history(root).empty());
    CHECK(project_files::replace_scene(copy, a));
    bool swapped = false;
    CHECK(!access.references([&](reference_recovery::Store &staged, const hub::RecoveryAccess::Size &) {
      swapped = staged.restore(listed.front(), deletion) && project_files::replace_scene(copy, b);
      return swapped;
    }));
    CHECK(swapped && fs::read_file(file, after) && original == after);
    CHECK(project_files::history(root).empty());
    CHECK(project_files::replace_scene(copy, a));
    bool removed = false;
    CHECK(!access.references([&](reference_recovery::Store &staged, const hub::RecoveryAccess::Size &) {
      removed = staged.restore(listed.front(), deletion) && fs::remove_file(copy);
      return removed;
    }));
    CHECK(removed && fs::read_file(file, after) && original == after);
    CHECK(project_files::history(root).empty());
    CHECK(fs::write_file(copy, a));
    CHECK(access.references([](reference_recovery::Store &staged, const hub::RecoveryAccess::Size &size) {
      std::vector<reference_recovery::Entry> rows;
      const auto now = std::time(nullptr);
      return staged.list(now, rows) && rows.size() == 1 && size(rows.front()) && staged.restore(rows.front(), now);
    }));
    Scene saved;
    CHECK(load_scene(file, saved, error));
    CHECK(saved.object_count() == 1 && live.current());
    CHECK(!project_files::history(root).empty());
    CHECK(fs::read_file(copy, after) && after == a);
    CHECK(access.references([&](reference_recovery::Store &staged, const hub::RecoveryAccess::Size &) {
      std::vector<reference_recovery::Entry> rows;
      // R7 retains the restored object as Missing until the engine returns.
      // Neither that status row nor the previous selection can restore it twice.
      const auto now = std::time(nullptr);
      return staged.list(now, rows) && rows.size() == 1 &&
             rows.front().state == reference_recovery::State::Missing &&
             rows.front().placement == listed.front().placement && rows.front().revision == listed.front().revision &&
             !staged.restore(rows.front(), now) && !staged.restore(listed.front(), now);
    }));
    CHECK(fs::write_file(file, "Changed outside the Hub"));
    seen = false;
    CHECK(!access.references(inspect));
    CHECK(!seen && live.current());
    CHECK(hub::closed_scene::select(prefs, fs::join(root, "Blendity.project")).destination.empty());
  });

  test("Hub keeps the selected recovery page on cancel and clears it on an invalid replacement", [] {
    HubFrames f;
    f.shell.navigate(hub::Section::Recovery);
    hub::closed_scene::Binding binding;
    binding.selected = "A.scene";
    binding.page = [](hub::Page &p) { p.ui.button(p.layout.row(), "Restore reference"); };
    auto frame = [&] {
      f.shell.frame(f.u, f.image, {}, [&](hub::Page &p) { binding.draw(p); });
    };
    frame();
    CHECK(f.u.button_rects.count("Restore reference"));
    binding.choose({});
    frame();
    CHECK(binding.selected == "A.scene" && f.u.button_rects.count("Restore reference"));
    const auto invalid = fs::join(test_dir(), "OutsideAssets.scene");
    CHECK(fs::write_file(invalid, "Not a project scene"));
    binding.choose(invalid);
    CHECK(binding.selected.empty() && binding.pending.valid());
    if (!binding.pending.valid()) return;
    binding.pending.wait();
    frame();
    CHECK(!binding.error.empty() && binding.selected.empty());
    CHECK(!f.u.button_rects.count("Restore reference"));
    CHECK(f.u.button_rects.count("Project recovery"));
  });
}
