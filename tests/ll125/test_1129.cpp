// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/editor/ll125/ll125_installer.h"

#include <chrono>

void run_ll125_1129_tests() {
  using namespace ll125;
  test("Live Link installer: preview, conflict protection, recovery and persistent update", [] {
    const std::string root = test_dir() + u8"/1129 café " + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    const auto source = root + "/bridges/godot/addons/blendity_livelink";
    const auto game = root + "/project";
    const auto plugin = game + "/addons/blendity_livelink";
    const auto settings = game + "/project.godot";
    const std::string config =
        "config_version=5\n[application]\nconfig/name=\"[editor_plugins]\"\nconfig/features=PackedStringArray(\"4.2\", \"Mobile\")\n";
    CHECK(fs::make_dirs(source) && fs::make_dirs(game));
    CHECK(fs::write_file(source + "/plugin.cfg", "[plugin]\nversion=\"1.2.5\"\nscript=\"plugin.gd\""));
    CHECK(fs::write_file(source + "/plugin.gd", "new"));
    auto run = [&](BridgeAction action, const std::function<bool()> &activate = {}) {
      return install_bridge(root + "/bridges", "godot", game, action, "", activate);
    };
    auto read = [](const std::string &name) {
      std::string bytes;
      fs::read_file(name, bytes);
      return bytes;
    };
    CHECK(fs::write_file(settings, "config_version=5\n;config/features=PackedStringArray(\"4.7\")\nconfig/features=PackedStringArray(\"4.1\")\n"));
    CHECK(!run(BridgeAction::Install).ok && !fs::exists(plugin));
    CHECK(fs::write_file(settings, config));
    CHECK(run(BridgeAction::Preview).message.find("missing") != std::string::npos);
    CHECK(!fs::exists(plugin) && read(settings) == config);
    CHECK(!run(BridgeAction::Install, [] { return false; }).ok);
    CHECK(!fs::exists(plugin) && read(settings) == config);
    CHECK(run(BridgeAction::Preview).message.find("missing") != std::string::npos);
    CHECK(run(BridgeAction::Install).ok);
    CHECK(read(settings).find(config + "\n[editor_plugins]") == 0);
    CHECK(run(BridgeAction::Preview).message.find("current 1.2.5") != std::string::npos);
    CHECK(fs::write_file(plugin + "/local.gd", "native"));
    CHECK(fs::write_file(plugin + "/plugin.gd", "local"));
    CHECK(run(BridgeAction::Preview).message.find("modified") != std::string::npos);
    CHECK(!run(BridgeAction::Install).ok && read(plugin + "/plugin.gd") == "local");
    const std::string old = "[plugin]\nversion=\"1.2.4\"\nscript=\"plugin.gd\"";
    CHECK(fs::write_file(plugin + "/plugin.cfg", old) && fs::write_file(settings, config));
    CHECK(run(BridgeAction::Preview).message.find("older 1.2.4") != std::string::npos);
    CHECK(fs::write_file(source + "/extra.gd", "extra"));
    bool activated = false;
    auto failed = run(BridgeAction::Replace, [&] {
      activated = read(plugin + "/plugin.gd") == "new" && read(settings) != config;
      return false;
    });
    CHECK(activated && !failed.ok && failed.message.find("rolled back") != std::string::npos);
    CHECK(read(plugin + "/plugin.cfg") == old && read(plugin + "/plugin.gd") == "local");
    CHECK(!fs::exists(plugin + "/extra.gd") && read(settings) == config);
    auto success = run(BridgeAction::Replace);
    CHECK(success.ok && read(plugin + "/local.gd") == "native");
    const auto pos = success.message.find(" | Backup ");
    CHECK(pos != std::string::npos);
    if (pos != std::string::npos) {
      const auto backup = success.message.substr(pos + 10);
      CHECK(read(backup + "/addons/blendity_livelink/plugin.gd.bak") == "local");
      CHECK(read(backup + "/project.godot.bak") == config);
    }
    CHECK(run(BridgeAction::Install).message.find("current") != std::string::npos);
  });

  test("Live Link installer: engine gates and explicit target", [] {
    const auto root = test_dir() + "/1129-hosts-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    Editor ed;
    ed.init_headless(800, 600);
    const auto source = ed.bridges_dir_for_test();
    if (source.empty()) return;
    CHECK(fs::make_dirs(root + "/Assets") && fs::make_dirs(root + "/ProjectSettings"));
    CHECK(fs::write_file(root + "/ProjectSettings/ProjectVersion.txt", "m_EditorVersion: 2021.3.10f1"));
    CHECK(!install_bridge(source, "unity", root, BridgeAction::Install).ok);
    CHECK(fs::write_file(root + "/ProjectSettings/ProjectVersion.txt", "m_EditorVersion: 2022.3.10f1"));
    CHECK(install_bridge(source, "unity", root, BridgeAction::Preview).ok && !fs::exists(root + "/Packages"));
    CHECK(!install_bridge(source, "unity", "", BridgeAction::Install).ok);
    CHECK(!install_bridge(source, "blender", root, BridgeAction::Install, "4.1").ok);
    CHECK(install_bridge(source, "blender", root, BridgeAction::Preview, "4.2").ok);
    CHECK(fs::write_file(root + "/game.uproject", R"({"EngineAssociation":"5.2"})"));
    CHECK(!install_bridge(source, "unreal", root, BridgeAction::Install).ok);
    CHECK(fs::write_file(root + "/game.uproject", R"({"EngineAssociation":"5.3"})"));
    CHECK(install_bridge(source, "unreal", root, BridgeAction::Preview).ok);
    CHECK(fs::write_file(root + "/game.uproject",
                         R"({"Description":"BlendityLiveLink","Plugins":[{"Name":"Other","Enabled":false},{"Name":"BlendityLiveLink","Enabled":true}]})"));
    const auto preview = install_bridge(source, "unreal", root, BridgeAction::Preview);
    CHECK(preview.ok && preview.message.find("enable in") == std::string::npos);
    CHECK(fs::write_file(root + "/other.UPROJECT", "{}"));
    CHECK(!install_bridge(source, "unreal", root, BridgeAction::Install).ok && !fs::exists(root + "/Plugins"));
  });
}
