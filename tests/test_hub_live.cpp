// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/editor/hub_live.h"
#include "../src/editor/saved_link.h"

#include <chrono>
#include <filesystem>
#include <thread>

namespace {

using ll125::BridgeAction;

std::string scratch_live() {
  const auto dir = std::filesystem::absolute(std::filesystem::u8path(test_dir()));
  return dir.u8string() + "/hub live " + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
}

void put(const std::string &path, const std::string &data) {
  CHECK(fs::make_dirs(path.substr(0, path.rfind('/'))));
  CHECK(fs::write_file(path, data));
}

std::string read_live(const std::string &path) {
  std::string text;
  CHECK(fs::read_file(path, text));
  return text;
}

void fixtures(const std::string &root) {
  const auto bridges = root + "/bridges/";
  put(bridges + "unity/com.blendity.livelink/package.json",
      R"({"name":"com.blendity.livelink","version":"2.1.1","unity":"2022.3"})");
  put(bridges + "unity/com.blendity.livelink/Editor/LiveLinkClient.cs", "client");
  put(bridges + "godot/addons/blendity_livelink/plugin.cfg", "[plugin]\nversion=\"2.1.2\"\nscript=\"plugin.gd\"");
  put(bridges + "godot/addons/blendity_livelink/plugin.gd", "plugin");
  put(bridges + "unreal/BlendityLiveLink/BlendityLiveLink.uplugin",
      R"({"FriendlyName":"Blendity Live Link","VersionName":"2.1.3"})");
  put(bridges + "unreal/BlendityLiveLink/Source/BlendityLiveLink/Private/BlendityLinkProtocol.cpp", "protocol");
  put(bridges + "blender/blendity_livelink/blender_manifest.toml",
      "schema_version = \"1.0.0\"\nid = \"blendity_livelink\"\nversion = \"2.1.4\"\nblender_version_min = \"4.2.0\"\n");
  put(bridges + "blender/blendity_livelink/__init__.py", "init");
  CHECK(fs::make_dirs(root + "/unity/Assets"));
  put(root + "/unity/ProjectSettings/ProjectVersion.txt", "m_EditorVersion: 2022.3.7f1");
  put(root + "/godot/project.godot", "config_version=5\nconfig/features=PackedStringArray(\"4.2\")\n");
  put(root + "/unreal/Room.uproject", R"({"EngineAssociation":"5.3"})");
  CHECK(fs::make_dirs(root + "/blender"));
}

}  // namespace

void run_hub_live_tests() {
  test("Include Autosaves is reachable by its label in compact Preferences and affects only this project", [] {
    const auto root = scratch_live(), other = scratch_live();
    const auto old = std::getenv("BLENDITY_PROJECT");
    const std::string prior = old ? old : "";
    set_env("BLENDITY_PROJECT", root);
    {
      Editor ed;
      ed.init_headless(800, 600);
      ed.record_buttons_for_test(true);
      ed.command("preferences");
      r34_steps(ed, 3);
      auto click_label = [&] {
        const auto id = "pref:livelink_autosaves";
        for (int n = 0; n < 80; ++n) {
          const auto dialog = ed.top_popup_rect_for_test();
          Recti row;
          if (!ed.button_rect_for_test(id, row)) return false;
          if (row.y >= dialog.y + 8 && row.bottom() <= dialog.bottom() - 8) {
            // Rows above can shift as optional library discovery finishes.
            ed.step_frame_headless();
            Recti stable;
            if (!ed.button_rect_for_test(id, stable) || !(stable == row)) continue;
            for (const auto &item : ed.ui_for_test().controls) {
              if (item.label != "Include Autosaves" || item.mark.empty()) continue;
              if (item.r.x < dialog.x || item.r.right() > dialog.right() || item.r.right() > 800) return false;
              const int x = item.mark.right() + 16, y = item.r.y + item.r.h / 2;
              if (x >= item.r.right()) return false;
              r34_click(ed, x, y);
              return true;
            }
            return false;
          }
          int x = dialog.x + dialog.w / 2, y = dialog.y + dialog.h / 2;
          ed.step_frame_headless({r34_mouse(R34ET::MouseMove, x, y)});
          auto wheel = r34_mouse(R34ET::Wheel, x, y);
          wheel.wheel_y = row.bottom() > dialog.bottom() - 8 ? -1.f : 1.f;
          ed.step_frame_headless({wheel});
          ed.step_frame_headless();
        }
        return false;
      };
      CHECK(!saved_link::include_auto(root));
      CHECK(click_label());
      CHECK(saved_link::include_auto(root));
      CHECK(!saved_link::include_auto(other));
      CHECK(click_label());
      CHECK(!saved_link::include_auto(root));
    }
    set_env("BLENDITY_PROJECT", prior);
  });

  test("Hub keyboard conflict review keeps an edited bridge on Escape and replaces only on confirmation", [] {
    const auto root = scratch_live();
    fixtures(root);
    hub::BridgeTarget target{root + "/bridges", "unity", root + "/unity", ""};
    CHECK(target.apply(target.preview(), BridgeAction::Install).ok);
    const auto file = target.folder + "/Packages/com.blendity.livelink/Editor/LiveLinkClient.cs";
    put(file, "local edit");
    const auto old = std::getenv("BLENDITY_BRIDGES_DIR");
    const std::string saved = old ? old : "";
    set_env("BLENDITY_BRIDGES_DIR", target.bridges);
    hub::Shell shell;
    shell.navigate(hub::Section::LiveLink);
    ui::Context u;
    u.record_buttons = true;
    Image image;
    image.resize(960, 960);
    auto page = hub::live_link_page();
    auto frame = [&](std::vector<platform::Event> events = {}) {
      CHECK(shell.frame(u, image, events, page));
    };
    auto key = [&](int code) {
      platform::Event e;
      e.type = platform::EventType::KeyDown;
      e.key = code;
      frame({e});
      e.type = platform::EventType::KeyUp;
      frame({e});
    };
    frame();
    set_env("BLENDITY_BRIDGES_DIR", saved);
    for (const auto &control : u.controls)
      if (control.label == "Engine project folder") u.focus_first_in(control.r);
    frame();
    CHECK(u.any_editing());
    std::vector<platform::Event> text;
    const char *it = target.folder.data(), *end = it + target.folder.size();
    while (it < end) {
      platform::Event e;
      e.type = platform::EventType::Text;
      e.codepoint = utf8_next(it, end);
      text.push_back(e);
    }
    frame(text);
    key(platform::KEY_TAB);
    CHECK(u.focus_rect() == u.button_rects["Preview Changes"]);
    key(platform::KEY_ENTER);
    auto wait_for = [&](const char *label) {
      for (int i = 0; i < 1000 && !u.button_rects.count(label); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        frame();
      }
      CHECK(u.button_rects.count(label));
    };
    wait_for("Review Conflict");
    u.focus_first_in(u.button_rects["Review Conflict"]);
    frame();
    key(platform::KEY_ENTER);
    CHECK(u.any_popup_open() && u.focus_rect() == u.button_rects["menu:Keep Current"]);
    key(platform::KEY_TAB);
    key(platform::KEY_ESCAPE);
    CHECK(!u.any_popup_open() && read_live(file) == "local edit");
    CHECK(u.focus_rect() == u.button_rects["Review Conflict"]);
    key(platform::KEY_ENTER);
    key(platform::KEY_TAB);
    CHECK(u.focus_rect() == u.button_rects["menu:Replace"]);
    key(platform::KEY_SPACE);
    wait_for("Preview Changes");
    CHECK(!u.any_popup_open() && read_live(file) == "client");
  });

  test("Hub Live Link previews four real package layouts before explicitly installing", [] {
    auto root = scratch_live();
    fixtures(root);
    struct Case {
      const char *engine, *version, *minimum, *installed;
    };
    const Case cases[] = {
        {"unity", "2.1.1", "2022.3", "Packages/com.blendity.livelink/package.json"},
        {"godot", "2.1.2", "4.2", "addons/blendity_livelink/plugin.cfg"},
        {"unreal", "2.1.3", "5.3", "Plugins/BlendityLiveLink/BlendityLiveLink.uplugin"},
        {"blender", "2.1.4", "4.2.0", "blendity_livelink/blender_manifest.toml"},
    };
    for (const auto &item : cases) {
      hub::BridgeTarget target{root + "/bridges", item.engine, root + "/" + item.engine, "4.2"};
      auto summary = hub::bridge_summary(target.bridges, target.engine);
      CHECK(summary.find(item.version) != std::string::npos && summary.find(item.minimum) != std::string::npos);
      auto file = target.folder + "/" + item.installed;
      auto review = target.preview();
      CHECK(review.ok && review.message.find("missing none") != std::string::npos);
      CHECK(!target.apply({}, BridgeAction::Install).ok && !fs::exists(file));
      CHECK(target.apply(review, BridgeAction::Install).ok && fs::exists(file));
      CHECK(!target.apply(review, BridgeAction::Install).ok);
      auto current = target.preview();
      CHECK(current.ok && current.message.find("current " + std::string(item.version)) != std::string::npos);
    }
  });

  test("Hub Live Link rejects incompatible and stale targets and preserves edited bridge files until replacement", [] {
    auto root = scratch_live();
    fixtures(root);
    hub::BridgeTarget target{root + "/bridges", "blender", root + "/blender", "4.1"};
    CHECK(!target.preview().ok && !fs::exists(target.folder + "/blendity_livelink"));
    target = {root + "/bridges", "godot", root + "/godot", ""};
    const auto config = target.folder + "/project.godot";
    const auto original = read_live(config);
    auto review = target.preview();
    CHECK(review.ok && read_live(config) == original);
    put(config, "config_version=5\nconfig/features=PackedStringArray(\"4.1\")\n");
    CHECK(!target.apply(review, BridgeAction::Install).ok && !fs::exists(target.folder + "/addons"));
    put(config, original);
    CHECK(target.apply(target.preview(), BridgeAction::Install).ok);
    const auto entry = target.folder + "/addons/blendity_livelink/plugin.gd";
    put(entry, "artist edits");
    put(target.folder + "/addons/blendity_livelink/custom.gd", "other");
    review = target.preview();
    CHECK(!target.apply(review, BridgeAction::Install).ok && read_live(entry) == "artist edits");
    auto replaced = target.apply(review, BridgeAction::Replace);
    CHECK(replaced.ok && replaced.message.find(" | Backup ") != std::string::npos);
    const std::string marker = " | Backup ";
    const auto pos = replaced.message.find(marker);
    if (replaced.ok && pos != std::string::npos) {
      const auto backup = replaced.message.substr(pos + marker.size());
      CHECK(read_live(fs::join(backup, "addons/blendity_livelink/plugin.gd.bak")) == "artist edits");
    }
    CHECK(read_live(entry) == "plugin" && read_live(target.folder + "/addons/blendity_livelink/custom.gd") == "other");
    target.folder.clear();
    CHECK(!target.preview().ok);
    CHECK(hub::bridge_summary(root + "/missing", "unity").empty());
  });

  test("Hub Live Link refuses same-summary changes to settings, bundled files and local edits", [] {
    const auto root = scratch_live();
    fixtures(root);
    hub::BridgeTarget target{root + "/bridges", "godot", root + "/godot", ""};
    const auto config = target.folder + "/project.godot";
    const auto original = read_live(config);
    const auto entry = target.folder + "/addons/blendity_livelink/plugin.gd";
    const auto source = target.bridges + "/godot/addons/blendity_livelink/plugin.gd";
    auto backup_count = [&] {
      int count = 0;
      for (const auto &file : std::filesystem::directory_iterator(std::filesystem::u8path(target.folder)))
        if (file.path().filename().u8string().find(".blendity-bridge-backup-") == 0) ++count;
      return count;
    };
    auto before = target.preview();
    put(config, original + "; local setting\n");
    CHECK(before.ok && target.preview().message == before.message);
    CHECK(!target.apply(before, BridgeAction::Install).ok);
    CHECK(read_live(config) == original + "; local setting\n" && !fs::exists(entry));
    CHECK(backup_count() == 0 && !fs::exists(target.folder + "/addons"));
    before = target.preview();
    put(source, "update");
    CHECK(before.ok && target.preview().message == before.message);
    CHECK(!target.apply(before, BridgeAction::Install).ok && !fs::exists(entry));
    CHECK(backup_count() == 0 && !fs::exists(target.folder + "/addons"));
    CHECK(target.apply(target.preview(), BridgeAction::Install).ok);
    const int backups = backup_count();
    CHECK(backups == 1);
    put(entry, "edit A");
    before = target.preview();
    put(entry, "edit B");
    CHECK(before.ok && target.preview().message == before.message);
    CHECK(!target.apply(before, BridgeAction::Replace).ok && read_live(entry) == "edit B");
    CHECK(backup_count() == backups);
    auto approved = target.apply(target.preview(), BridgeAction::Replace);
    CHECK(approved.ok && read_live(entry) == "update");
    const auto pos = approved.message.find(" | Backup ");
    CHECK(pos != std::string::npos);
    if (pos != std::string::npos)
      CHECK(read_live(approved.message.substr(pos + 10) + "/addons/blendity_livelink/plugin.gd.bak") == "edit B");
  });

  test("Hub Live Link rejects another extensions folder and requires a fresh preview after version edits", [] {
    const auto root = scratch_live();
    fixtures(root);
    hub::BridgeTarget target{root + "/bridges", "blender", root + "/blender", "4.2"};
    auto review = target.preview();
    CHECK(review.ok);
    target.folder = root + "/second";
    CHECK(fs::make_dirs(target.folder));
    CHECK(!target.apply(review, BridgeAction::Install).ok);
    CHECK(!fs::exists(target.folder + "/blendity_livelink"));
    target.folder = root + "/blender";
    target.blender_version = "4.3";
    CHECK(target.preview().ok && !target.apply(review, BridgeAction::Install).ok);
    CHECK(!target.apply(target.preview(), BridgeAction::Replace).ok);
    CHECK(!fs::exists(target.folder + "/blendity_livelink"));
  });

  test("Hub Live Link browsing selects a bridge without opening a project or exposing an install action", [] {
    auto root = scratch_live();
    fixtures(root);
    auto old = std::getenv("BLENDITY_BRIDGES_DIR");
    const std::string saved = old ? old : "";
    set_env("BLENDITY_BRIDGES_DIR", root + "/bridges");
    hub::Shell shell;
    shell.navigate(hub::Section::LiveLink);
    ui::Context u;
    u.record_buttons = true;
    u.font.load_system_ui_font(13.0f);
    Image image;
    image.resize(1000, 680);
    auto page = hub::live_link_page();
    CHECK(shell.frame(u, image, {}, page));
    set_env("BLENDITY_BRIDGES_DIR", saved);
    const auto label = hub::bridge_summary(root + "/bridges", "blender");
    const auto r = u.button_rects[label];
    CHECK(r.w > 0 && r.h > 0);
    platform::Event e;
    e.x = r.x + r.w / 2;
    e.y = r.y + r.h / 2;
    e.type = platform::EventType::MouseDown;
    CHECK(shell.frame(u, image, {e}, page));
    e.type = platform::EventType::MouseUp;
    CHECK(shell.frame(u, image, {e}, page));
    bool has_version = false;
    for (const auto &control : u.controls)
      if (control.label == "Blender version, e.g. 4.2") has_version = true;
    CHECK(has_version && !shell.target && !shell.result);
    CHECK(!u.button_rects.count("Install bridge") && !u.button_rects.count("Back up and replace bridge"));

    auto click = [&](Recti rect) {
      CHECK(!rect.empty());
      e.x = rect.x + rect.w / 2;
      e.y = rect.y + rect.h / 2;
      e.type = platform::EventType::MouseDown;
      CHECK(shell.frame(u, image, {e}, page));
      e.type = platform::EventType::MouseUp;
      CHECK(shell.frame(u, image, {e}, page));
    };
    auto type = [&](const char *field, const std::string &value) {
      Recti rect{};
      for (const auto &c : u.controls)
        if (c.label == field) rect = c.r;
      click(rect);
      std::vector<platform::Event> events;
      const char *p = value.data(), *end = p + value.size();
      while (p < end) {
        platform::Event text;
        text.type = platform::EventType::Text;
        text.codepoint = utf8_next(p, end);
        events.push_back(text);
      }
      CHECK(shell.frame(u, image, events, page));
    };
    type("Blender version, e.g. 4.2", "4.2");
    type("User extensions folder", root + "/blender");
    click(u.button_rects["Preview Changes"]);
    for (int i = 0; i < 1000 && !u.button_rects.count("Install bridge"); ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
      if (!shell.frame(u, image, {}, page)) break;
    }
    CHECK(u.button_rects.count("Install bridge"));
    type("Blender version, e.g. 4.2", "1");
    CHECK(!u.button_rects.count("Install bridge") && !u.button_rects.count("Back up and replace bridge"));
    CHECK(!fs::exists(root + "/blender/blendity_livelink") && !shell.target && !shell.result);
  });

  test("Reinstall keeps five complete Unity packages and restores a selected same-version backup", [] {
    const auto root = scratch_live();
    fixtures(root);
    hub::BridgeTarget target{root + "/bridges", "unity", root + "/unity", ""};
    const auto dir = target.folder + "/Packages/com.blendity.livelink";
    const auto file = dir + "/Editor/LiveLinkClient.cs";
    const auto script = target.bridges + "/unity/com.blendity.livelink/Editor/LiveLinkClient.cs";
    const auto extra = target.bridges + "/unity/com.blendity.livelink/Editor/New.cs";
    CHECK(target.apply(target.preview(), BridgeAction::Install).ok);
    CHECK(ll125::bridge_history(target.folder, "unity").empty());
    put(file + ".meta", "guid: a");
    put(dir + "/custom.txt", "private");
    const auto old_manifest = read_live(dir + "/package.json");
    std::string oldest;
    for (int i = 1; i <= 6; ++i) {
      put(file, "edit " + std::to_string(i));
      put(script, "update " + std::to_string(i));
      if (i == 4) {
        put(extra, "new file");
        put(extra + ".meta", "shipped");
      }
      auto before = target.preview();
      CHECK(before.ok && before.message.find("modified 2.1.1") != std::string::npos);
      auto updated = target.apply(before, BridgeAction::Replace);
      CHECK(updated.ok && read_live(file) == "update " + std::to_string(i));
      const auto versions = ll125::bridge_history(target.folder, "unity");
      CHECK(versions.size() == size_t(std::min(i, 5)));
      if (versions.empty()) return;
      if (i == 1) oldest = versions[0].id;
    }
    auto saved = ll125::bridge_history(target.folder, "unity");
    if (saved.size() != 5) return;
    CHECK(saved.back().id != oldest && saved.back().label.find("2.1.1") == 0);
    CHECK(ll125::bridge_history(target.folder, "godot").empty());
    const auto restore = [&](const std::string &id) {
      return ll125::install_bridge(target.bridges, target.engine, target.folder, BridgeAction::Restore, "", {}, nullptr, id);
    };
    CHECK(!restore(oldest).ok);
    put(file + ".meta", "new guid");
    put(dir + "/custom.txt", "after");
    put(dir + "/untouched.txt", "keep");
    put(dir + "/Editor/New.cs.meta", "edited metadata");
    CHECK(restore(saved.back().id).ok);
    CHECK(read_live(file) == "edit 2" && read_live(file + ".meta") == "guid: a");
    CHECK(read_live(dir + "/custom.txt") == "private" && read_live(dir + "/package.json") == old_manifest);
    CHECK(read_live(dir + "/untouched.txt") == "keep" && !fs::exists(dir + "/Editor/New.cs"));
    CHECK(read_live(dir + "/Editor/New.cs.meta") == "edited metadata");
    CHECK(ll125::bridge_history(target.folder, "unity").size() == 5);
    CHECK(restore("").ok && read_live(file) == "update 6");
    CHECK(read_live(file + ".meta") == "new guid" && read_live(dir + "/Editor/New.cs") == "new file");
    auto other = scratch_live();
    fixtures(other);
    CHECK(!ll125::install_bridge(target.bridges, target.engine, other + "/unity", BridgeAction::Restore).ok);
    CHECK(!fs::exists(other + "/unity/Packages"));
  });

  test("Incomplete package repairs keep protected copies outside the five usable restore slots", [] {
    for (bool missing_manifest : {true, false}) {
      const auto root = scratch_live();
      fixtures(root);
      hub::BridgeTarget target{root + "/bridges", "unity", root + "/unity", ""};
      const auto dir = target.folder + "/Packages/com.blendity.livelink";
      const auto entry = dir + "/Editor/LiveLinkClient.cs";
      if (!missing_manifest)
        put(dir + "/package.json", read_live(target.bridges + "/unity/com.blendity.livelink/package.json"));
      else put(entry, "legacy");
      put(dir + "/custom.txt", "original");
      auto repair = target.apply(target.preview(), BridgeAction::Replace);
      CHECK(repair.ok && ll125::bridge_history(target.folder, "unity").empty());
      const auto split = repair.message.find(" | Backup ");
      CHECK(split != std::string::npos);
      if (split == std::string::npos) return;
      const auto backup = repair.message.substr(split + 10);
      CHECK(fs::exists(backup + "/completed.txt") && fs::exists(backup + "/protected.txt"));
      for (int i = 0; i < 6; ++i) {
        put(entry, "local " + std::to_string(i));
        CHECK(target.apply(target.preview(), BridgeAction::Replace).ok);
      }
      CHECK(ll125::bridge_history(target.folder, "unity").size() == 5);
      CHECK(read_live(backup + "/Packages/com.blendity.livelink/custom.txt.bak") == "original");
    }
  });

  test("Restore works with a broken Unity manifest and preserves the damaged package separately", [] {
    const auto root = scratch_live();
    fixtures(root);
    hub::BridgeTarget target{root + "/bridges", "unity", root + "/unity", ""};
    const auto dir = target.folder + "/Packages/com.blendity.livelink";
    const auto manifest = dir + "/package.json", entry = dir + "/Editor/LiveLinkClient.cs";
    CHECK(target.apply(target.preview(), BridgeAction::Install).ok);
    const auto original = read_live(manifest);
    put(entry, "local edits");
    CHECK(target.apply(target.preview(), BridgeAction::Replace).ok);
    put(manifest, "{truncated");
    auto preview = target.preview();
    CHECK(preview.ok && preview.message.find("modified damaged") != std::string::npos);
    const auto restored = ll125::install_bridge(target.bridges, target.engine, target.folder,
                                                BridgeAction::Restore, "", {}, &preview);
    CHECK(restored.ok && read_live(manifest) == original && read_live(entry) == "local edits");
    CHECK(ll125::bridge_history(target.folder, "unity").size() == 1);
    const auto split = restored.message.find(" | Backup ");
    CHECK(split != std::string::npos);
    if (split == std::string::npos) return;
    const auto backup = restored.message.substr(split + 10);
    CHECK(fs::exists(backup + "/protected.txt"));
    CHECK(read_live(backup + "/Packages/com.blendity.livelink/package.json.bak") == "{truncated");
    put(manifest, R"({"name":"another.package","version":"1.2.7"})");
    CHECK(!target.preview().ok);
  });

  test("Failed replacement, corrupt restore and unsafe backup input keep the existing package intact", [] {
    const auto root = scratch_live();
    fixtures(root);
    hub::BridgeTarget target{root + "/bridges", "godot", root + "/godot", ""};
    const auto dir = target.folder + "/addons/blendity_livelink";
    const auto file = dir + "/plugin.gd";
    auto run = [&](BridgeAction action, const std::function<bool()> &activate = {}) {
      return ll125::install_bridge(target.bridges, target.engine, target.folder, action, "", activate);
    };
    CHECK(run(BridgeAction::Install).ok);
    put(file, "artist edit");
    const auto failed = run(BridgeAction::Replace, [] { return false; });
    CHECK(!failed.ok && read_live(file) == "artist edit" && ll125::bridge_history(target.folder, "godot").empty());
    auto installed = run(BridgeAction::Replace);
    CHECK(installed.ok && read_live(file) == "plugin");
    const auto split = installed.message.find(" | Backup ");
    CHECK(split != std::string::npos);
    if (split == std::string::npos) return;
    put(installed.message.substr(split + 10) + "/addons/blendity_livelink/plugin.gd.bak", "corrupted");
    CHECK(!run(BridgeAction::Restore).ok && read_live(file) == "plugin");
    put(file, "second edit");
    std::error_code ec;
    std::filesystem::create_hard_link(std::filesystem::u8path(file), std::filesystem::u8path(dir + "/linked.gd"), ec);
    if (!ec) CHECK(!run(BridgeAction::Replace).ok && read_live(file) == "second edit");
  });

}
