// SPDX-License-Identifier: GPL-2.0-or-later
#include "hub_live.h"
#include "common_controls.h"

#include "../core/core.h"
#include "../core/json.h"
#include "../core/link_capabilities.h"
#include "../scene/ll125/ll125_protocol.h"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <future>
#include <memory>
#include <sstream>

namespace bl::hub {
namespace {

using ll125::BridgeAction;
using ll125::BridgeResult;

struct Package {
  const char *engine, *name, *manifest;
};

constexpr Package packages[] = {
    {"unity", "Unity", "unity/com.blendity.livelink/package.json"},
    {"blender", "Blender", "blender/blendity_livelink/blender_manifest.toml"},
    {"godot", "Godot", "godot/addons/blendity_livelink/plugin.cfg"},
    {"unreal", "Unreal", "unreal/BlendityLiveLink/BlendityLiveLink.uplugin"},
};

// Match Editor::bridges_dir without constructing an editor during startup.
std::string bundle() {
  if (const char *dir = std::getenv("BLENDITY_BRIDGES_DIR"); dir && *dir) return dir;
  const auto exe = fs::executable_dir();
  for (const auto &dir : {fs::join(exe, "bridges"), fs::join(exe, "../Resources/bridges"),
                          fs::join(exe, "../../bridges"), fs::join(fs::current_dir(), "bridges")})
    if (fs::is_dir(fs::join(dir, "unity"))) return dir;
  return {};
}

std::string quoted(const std::string &text, const std::string &key) {
  std::istringstream lines(text);
  std::string line;
  while (std::getline(lines, line)) {
    auto start = line.find_first_not_of(" \t");
    if (start == line.npos || line.compare(start, key.size(), key)) continue;
    auto equal = line.find_first_not_of(" \t", start + key.size());
    if (equal == line.npos || line[equal] != '=') continue;
    auto value = line.find_first_not_of(" \t", equal + 1);
    if (value == line.npos || line[value] != '"') return {};
    auto end = line.find('"', value + 1);
    if (end != line.npos) return line.substr(value + 1, end - value - 1);
  }
  return {};
}

std::string describe(const Package &package, const std::string &text) {
  const std::string engine = package.engine;
  std::string version, requirement;
  if (engine == "unity" || engine == "unreal") {
    JsonParser parser{text.data(), text.data() + text.size()};
    if (text.compare(0, 3, "\xef\xbb\xbf") == 0) parser.p += 3;
    const auto j = parser.value();
    parser.ws();
    if (!parser.ok || parser.p != parser.e) return {};
    if (engine == "unity" && j["name"].str == "com.blendity.livelink") {
      version = j["version"].str;
      requirement = j["unity"].str;
    } else if (engine == "unreal" && j["FriendlyName"].str == "Blendity Live Link") {
      version = j["VersionName"].str;
      requirement = "5.3";
    }
  } else {
    if (engine == "blender" && quoted(text, "id") == "blendity_livelink") requirement = quoted(text, "blender_version_min");
    if (engine == "godot" && quoted(text, "script") == "plugin.gd") requirement = "4.2";
    version = quoted(text, "version");
  }
  if (version.empty() || requirement.empty()) return {};
  const auto range = engine == "godot" ? " to 4.x" : engine == "unreal" ? " to 5.x" : "+";
  return std::string(package.name) + "   " + version + "   |   " + package.name + " " + requirement + range;
}

// The installer returns a human-readable report. Only interpret the state
// immediately after the host, never a state-like string in a destination path.
bool state_is(const BridgeResult &review, const std::string &state) {
  auto pos = review.message.find(" | ");
  return review.ok && pos != std::string::npos && !review.message.compare(pos + 3, state.size() + 1, state + " ");
}

bool needs_replace(const BridgeResult &review) {
  return state_is(review, "older") || state_is(review, "modified");
}

}  // namespace

std::string bridge_summary(const std::string &bridges, const std::string &engine) {
  if (bridges.empty()) return {};
  for (const auto &package : packages) {
    if (package.engine != engine) continue;
    std::string text;
    const auto path = fs::join(bridges, package.manifest);
    std::error_code error;
    if (std::filesystem::file_size(std::filesystem::u8path(path), error) > 65536 || error) return {};
    if (fs::read_file(path, text)) return describe(package, text);
  }
  return {};
}

ll125::BridgeResult BridgeTarget::preview() const try {
  if (!std::filesystem::u8path(folder).is_absolute() || !fs::is_dir(folder))
    return {false, "Choose an existing folder with an absolute path."};
  return ll125::install_bridge(bridges, engine, folder, BridgeAction::Preview, blender_version);
} catch (const std::exception &e) {
  return {false, e.what()};
}

ll125::BridgeResult BridgeTarget::apply(const BridgeResult &review, BridgeAction action) const {
  if (!review.ok || (needs_replace(review) ? action != BridgeAction::Replace : action != BridgeAction::Install))
    return {false, "Review these changes first."};
  return ll125::install_bridge(bridges, engine, folder, action, blender_version, {}, &review);
}

namespace {

void paragraph(Page &page, const std::string &text) {
  for (const auto &line : page.ui.wrap_lines(text, page.layout.area.w))
    page.ui.label(page.layout.row(), text.substr(line.first, line.second - line.first));
}

struct LivePage : std::enable_shared_from_this<LivePage> {
  ui::Id revision = 0;
  BridgeTarget target;
  std::vector<std::string> labels;
  struct ActionResult {
    BridgeResult result;
    std::vector<ll125::BridgeBackup> history;
  };
  std::future<ActionResult> pending;
  std::vector<ll125::BridgeBackup> backups;
  int selected_backup = 0;
  BridgeResult review{}, result{};
  bool previewing = false;

  void refresh() {
    target.bridges = bundle();
    labels.clear();
    for (const auto &package : packages) {
      auto label = bridge_summary(target.bridges, package.engine);
      labels.push_back(label.empty() ? std::string(package.name) + "   |   Bundle unavailable" : label);
    }
    clear();
  }

  void clear() {
    ++revision;
    backups.clear();
    selected_backup = 0;
    review = {};
    result = {};
  }

  void start(BridgeAction action) try {
    previewing = action == BridgeAction::Preview;
    const std::string id = action == BridgeAction::Restore ? backups.at(selected_backup).id : "";
    pending = std::async(std::launch::async, [item = target, before = review, action, id] {
      if (action == BridgeAction::Preview) {
        auto check = item.preview();
        auto history = check.ok ? ll125::bridge_history(item.folder, item.engine) : std::vector<ll125::BridgeBackup>{};
        return ActionResult{std::move(check), std::move(history)};
      }
      if (action == BridgeAction::Restore)
        return ActionResult{ll125::install_bridge(item.bridges, item.engine, item.folder, action, item.blender_version, {}, &before, id), {}};
      return ActionResult{item.apply(before, action), {}};
    });
    clear();
  } catch (const std::exception &e) {
    clear();
    result = {false, e.what()};
  }

  void select(Page &p) {
    auto &u = p.ui;
    u.label(p.layout.row(), "Bundled bridges and supported engine versions", u.theme.text_bright);
    size_t i = 0;
    for (const auto &package : packages) {
      const bool selected = target.engine == package.engine;
      if (u.button(p.layout.row(), labels[i++], selected) && !selected) {
        target = {target.bridges, package.engine, "", ""};
        clear();
      }
    }
    u.push_id(target.engine.c_str());
    const bool blender = target.engine == "blender";
    if (blender) {
      paragraph(p, "Choose extensions/user_default. Enter your Blender version and enable the add-on in Blender after installation.");
      if (u.text_field(u.id("Blender version"), p.layout.row(), target.blender_version, nullptr, "Blender version, e.g. 4.2")) clear();
    }
    if (u.text_field(u.id("Bridge destination"), p.layout.row(), target.folder, nullptr,
                     blender ? "User extensions folder" : "Engine project folder")) clear();
    u.pop_id();
    if (p.window && u.button(p.layout.row(), "Choose folder...")) {
      std::string picked;
      if (platform::folder_dialog(p.window, blender ? "Choose user extensions" : "Choose engine project", target.folder, picked)) {
        target.folder = picked;
        clear();
      }
    }
    if (u.button_enabled(p.layout.row(), "Preview Changes", !target.folder.empty() && (!blender || !target.blender_version.empty()),
                         "Enter a folder and, for Blender, a version.")) start(BridgeAction::Preview);
  }

  void confirm(Page &p) {
    if (!review.ok) return;
    if (!backups.empty()) {
      std::vector<const char *> choices;
      for (const auto &backup : backups) choices.push_back(backup.label.c_str());
      p.ui.label(p.layout.row(), "Previous installations", p.ui.theme.text_bright);
      p.ui.combo(p.ui.id("Bridge backup"), p.layout.row(), selected_backup, choices.data(), int(choices.size()));
      if (p.ui.button(p.layout.row(), "Restore selected backup")) return start(BridgeAction::Restore);
    }
    if (state_is(review, "current") && review.message.find(" | enable in ") == std::string::npos)
      return paragraph(p, "Bridge is current. No changes needed.");
    if (state_is(review, "newer")) return paragraph(p, "A newer bridge is installed. Downgrades are blocked.");
    if (review.message.find(" unknown | ") == target.engine.size())
      paragraph(p, "Engine version unknown. Check the supported range before installing.");
    else
      paragraph(p, "Engine version meets the bridge requirements.");
    if (!needs_replace(review)) {
      if (p.ui.button(p.layout.row(), "Install bridge")) start(BridgeAction::Install);
      return;
    }
    paragraph(p, "Reinstall replaces local edits after backup. Keeps the last five installations.");
    if (p.ui.button(p.layout.row(), "Reinstall bridge")) return start(BridgeAction::Replace);
    const auto details = "Back up and replace the " + target.engine + " bridge in " + target.folder +
                         "? Replacement overwrites local bridge edits.";
    ui::common::conflict(p.ui, p.layout, revision, details, [weak = weak_from_this(), seen = revision] {
      // The popup runs after the page. A refresh can invalidate it in the same frame.
      auto page = weak.lock();
      if (!page || page->revision != seen || page->pending.valid() || !needs_replace(page->review)) return;
      page->start(BridgeAction::Replace);
    });
  }

  void draw(Page &p) {
    if (labels.empty()) {
      target.engine = packages[0].engine;
      refresh();
    }
    paragraph(p, "Sync is off in the Hub. Open a project to connect.");
    if (pending.valid()) {
      if (pending.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
        ui::common::progress(p.ui, p.layout, previewing ? "Checking bridge files" : "Installing bridge", -1);
        p.ui.next_wakeup = now_seconds() + 0.1;
        return;
      }
      auto finished = pending.get();
      result = std::move(finished.result);
      backups = std::move(finished.history);
      if (previewing) review = result;
      else if (result.ok) result.message = "Bridge updated. " + result.message;
    }
    select(p);
    if (!result.message.empty()) paragraph(p, result.message);
    confirm(p);
    if (pending.valid() || !p.advanced_toggle()) return;
    if (p.ui.button(p.layout.row(), "Refresh bundled versions")) refresh();
    // There is no bound receiver before project startup. List the actual
    // negotiation keys without granting features based on package versions.
    static const auto rows = link127::report([](const char *key, int version) {
      return ll125::check(ll125::Offer{}, key, version).supported;
    }, false);
    paragraph(p, "Features checked when a receiver connects");
    const char *groups[] = {"Geometry", "Images", "Lighting", "Import"};
    for (auto group : {link127::Group::Geometry, link127::Group::Image, link127::Group::Lighting, link127::Group::Import}) {
      std::string waiting = groups[int(group)];
      for (const auto &row : rows)
        if (row.group == group && !row.supported) waiting += "  " + std::string(row.key);
      paragraph(p, waiting);
    }
  }
};

}  // namespace

DrawPage live_link_page() {
  return [state = std::make_shared<LivePage>()](Page &page) { state->draw(page); };
}

}  // namespace bl::hub
