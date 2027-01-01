// SPDX-License-Identifier: GPL-2.0-or-later
#include "hub_settings.h"
#include "common_controls.h"

#include "../core/core.h"
#include "../core/project_files.h"
#include "export_results.h"
#include "learn.h"

#include <algorithm>
#include <cstdlib>
#include <iterator>
#include <optional>
#include <sstream>
#include <utility>
#include <vector>

namespace bl::hub {
namespace {
using project_settings::Store;
using export_preferences::Fields;
constexpr const char *profiles[] = {"Global", "Unity", "Unreal", "Godot", "Blender"};
constexpr const char *defaults_keys[] = {"lighting", "placement", "performance", "history_budget_bytes",
                                         "history_storage", "backup_failure"};

std::string directory(std::string_view profile) {
  if (std::find(std::begin(profiles), std::end(profiles), profile) == std::end(profiles)) return {};
  const char *env = std::getenv("BLENDITY_PREFS_DIR");
  const auto root = env ? std::string(env) : fs::join(fs::home_dir(), ".blendity");
  if (root.empty()) return {};
  return fs::join(fs::join(root, "Hub"), std::string(profile));
}

struct Profile {
  Store data;
  std::string folder, original;
  bool ready = false;

  bool load(std::string_view name) {
    folder = directory(name);
    original.clear();
    ready = !folder.empty() && (!fs::exists(folder) || project_files::read_artist_settings(folder, original)) &&
            data.load(original);
    return ready;
  }

  bool save() {
    const auto bytes = data.save();
    if (!ready || bytes.empty() || !fs::make_dirs(folder) ||
        !project_files::save_artist_settings(folder, original, bytes)) {
      data.load(original);
      return false;
    }
    original = bytes;
    return true;
  }
};

void paragraph(Page &p, const std::string &text) {
  const int width = std::max(1, p.layout.area.w - p.layout.indent);
  for (const auto &span : p.ui.wrap_lines(text, width))
    p.ui.label(p.layout.row(), text.substr(span.first, span.second - span.first));
}

struct Choice {
  const char *label;
  const char *value;
};

template<size_t N>
bool choose(Page &p, const char *title, std::string &value, const Choice (&choices)[N]) {
  int selected = int(N);
  const char *labels[N + 1];
  for (size_t i = 0; i < N; ++i) {
    labels[i] = choices[i].label;
    if (value == choices[i].value) selected = int(i);
  }
  labels[N] = value.c_str();
  p.ui.label(p.layout.row(), title);
  if (!p.ui.combo(p.ui.id(title), p.layout.row(), selected, labels, int(N) + (selected == int(N))) ||
      selected < 0 || selected >= int(N)) return false;
  value = choices[selected].value;
  return true;
}

bool put(Store &store, const std::string &key, const std::string &value) {
  return value.empty() ? store.reset(key) : store.set(key, value);
}

bool project_options(Page &p, Store &store, bool &valid) {
  bool changed = false;
  auto option = [&](const char *title, const char *key, const auto &choices) {
    std::string value = store.has_override(key) ? store.get(key) : "";
    if (!choose(p, title, value, choices)) return;
    changed = true;
    valid &= put(store, key, value);
  };
  static constexpr Choice lighting[] = {{"Template", ""}, {"Hybrid", "hybrid"}, {"Blendity", "blendity"}, {"Engine", "engine"}};
  static constexpr Choice placement[] = {{"Blockout", ""}, {"Free", "free"}, {"Editor", "editor"}};
  static constexpr Choice performance[] = {{"Template", ""}, {"Balanced", "balanced"}, {"Maximum", "maximum"}, {"Efficient", "efficient"}};
  static constexpr Choice budget[] = {{"Adaptive", ""}, {"256 MiB", "268435456"}, {"1 GiB", "1073741824"},
                                      {"4 GiB", "4294967296"}, {"16 GiB", "17179869184"}};
  static constexpr Choice storage[] = {{"Local cache", ""}, {"With the project", "project"}, {"Engine cache", "engine"}};
  static constexpr Choice failure[] = {{"Retry automatically", ""}, {"Ask each time", "ask"}, {"Pause sync", "pause"}};
  p.ui.label(p.layout.row(), "New project defaults", p.ui.theme.text_bright);
  option("Lighting", "lighting", lighting);
  option("Snapping", "placement", placement);
  option("Performance", "performance", performance);
  option("Mesh history limit", "history_budget_bytes", budget);
  paragraph(p, "Engine cache requires a local folder. In each project choose Live Link > Enable engine backups.");
  option("Backup storage", "history_storage", storage);
  option("If a backup fails", "backup_failure", failure);
  return changed;
}

bool image_options(Page &p, Store &store, const char *title, const std::string &prefix,
                   const Fields &base, Fields values, bool &valid) {
  static constexpr Choice sizes[] = {{"Inherit", ""}, {"Automatic", "auto"}, {"Original", "original"},
                                     {"512", "512"}, {"1024", "1024"}, {"2048", "2048"}, {"4096", "4096"}, {"8192", "8192"}};
  static constexpr Choice formats[] = {{"Inherit", ""}, {"Automatic", "auto"}, {"PNG", "png"}, {"JPEG", "jpeg"}, {"EXR", "exr"}};
  static constexpr Choice levels[] = {{"Inherit", ""}, {"Automatic", "auto"}, {"0", "0"}, {"25", "25"},
                                      {"50", "50"}, {"75", "75"}, {"90", "90"}, {"100", "100"}};
  static constexpr Choice atlas_sizes[] = {{"Inherit", ""}, {"Automatic", "auto"}, {"Original", "original"},
                                           {"512", "512"}, {"1024", "1024"}, {"2048", "2048"}};
  static constexpr Choice atlas_formats[] = {{"Inherit", ""}, {"Automatic", "auto"}, {"Linear HDR", "hdr"}};
  static constexpr Choice atlas_levels[] = {{"Inherit", ""}, {"Automatic", "auto"}, {"Uncompressed", "0"}};
  const bool atlas = prefix == "lightmap_";
  p.ui.push_id(title);
  p.ui.label(p.layout.row(), title, p.ui.theme.text_bright);
  bool changed = atlas ? choose(p, "Resolution", values.resolution, atlas_sizes)
                       : choose(p, "Resolution", values.resolution, sizes);
  changed |= atlas ? choose(p, "Format", values.format, atlas_formats) : choose(p, "Format", values.format, formats);
  changed |= atlas ? choose(p, "Compression", values.compression, atlas_levels)
                   : choose(p, "Compression", values.compression, levels);
  p.ui.pop_id();
  if (p.advanced) changed |= export_results::draw(p.ui, p.layout, title, base, values);
  if (!changed) return false;
  valid &= put(store, prefix + "resolution", values.resolution);
  valid &= put(store, prefix + "format", values.format);
  valid &= put(store, prefix + "compression", values.compression);
  return true;
}

struct Settings {
  int selected = 0;
  Profile profile;
  Profile global;
  std::optional<std::string> previous;
  std::string message;

  void reload() {
    previous.reset();
    message.clear();
    profile.load(profiles[selected]);
    if (selected) global.load(profiles[0]);
  }

  void draw(Page &p) {
    p.ui.label(p.layout.row(), "Local profile", p.ui.theme.text_bright);
    if (p.ui.combo(p.ui.id("Local profile"), p.layout.row(), selected, profiles, int(std::size(profiles))) ||
        profile.folder.empty()) reload();
    if (p.ui.button(p.layout.row(), "Reload saved choices")) reload();
    if (!profile.ready || (selected && !global.ready)) {
      paragraph(p, "Cannot read local settings. Check the profile folder and reload. Nothing was replaced.");
      return;
    }
    // Save through the same compare-and-write path as a normal choice.
    // Reloading or switching profiles invalidates the one-step undo.
    if (ui::common::undo(p.ui, p.layout, previous.has_value())) {
      if (profile.data.load(*previous) && profile.save()) {
        previous.reset();
        message = "Last profile change undone.";
      } else {
        message = "Could not undo. Check permissions or reload the latest choices.";
      }
      p.ui.redraw = true;
    }
    paragraph(p, message.empty() ? "Changes save on this computer. Existing project files stay unchanged." : message);
    Store &edited = profile.data;
    p.ui.push_id(profiles[selected]);
    bool valid = true;
    bool changed = !selected && project_options(p, edited, valid);
    p.ui.label(p.layout.row(), "Export preferences", p.ui.theme.text_bright);
    paragraph(p, selected ? "Engine choices override project defaults. This preview uses global defaults without a project."
                          : "Projects, engines and individual assets can override these choices.");
    p.advanced_toggle();
    const auto base = selected ? export_defaults(global.data) : export_preferences::Preferences{};
    const auto values = export_defaults(edited);
    changed |= image_options(p, edited, "Textures", "texture_", base.texture, values.texture, valid);
    changed |= image_options(p, edited, "Lightmaps", "lightmap_", base.lightmap, values.lightmap, valid);
    p.ui.pop_id();
    if (!changed) return;
    p.ui.redraw = true;
    if (!valid) {
      profile.data.load(profile.original);
      message = "This choice cannot be stored in the current profile.";
      return;
    }
    auto before = profile.original;
    if (profile.save()) {
      previous = std::move(before);
      message = "Saved locally.";
    } else {
      message = "Could not save. Check permissions or reload the latest choices.";
    }
  }
};

struct Learn {
  int topic = 0;
  std::vector<const char *> titles;

  Learn() {
    for (int i = 0; i < lesson_count(); ++i) titles.push_back(lesson(i).title);
  }

  void draw(Page &p) {
    p.ui.label(p.layout.row(), "Example projects", p.ui.theme.text_bright);
    paragraph(p, "For a lighting study, choose Studio in New Project. For a game scene, choose Game. "
                 "Use Mobile to try a smaller performance budget. Choose an empty folder for each example.");
    if (p.ui.button(p.layout.row(), "Studio example - light a material")) topic = std::max(0, lesson_index("materials"));
    if (p.ui.button(p.layout.row(), "Game example - build a room")) topic = std::max(0, lesson_index("rooms"));
    if (p.ui.button(p.layout.row(), "Start an example in New Project")) p.navigate(Section::NewProject);
    p.ui.label(p.layout.row(), "Hub reference", p.ui.theme.text_bright);
    paragraph(p, "Projects opens an existing project. Recovery helps locate missing files. "
                 "Settings saves defaults locally. A texture or lightmap field set to Inherit follows the next "
                 "available level. Automatic asks the exporter to choose a value.");
    if (titles.empty()) return;
    p.ui.label(p.layout.row(), "Offline tutorials and documentation", p.ui.theme.text_bright);
    p.ui.combo(p.ui.id("Tutorial"), p.layout.row(), topic, titles.data(), int(titles.size()));
    const auto &entry = lesson(topic);
    paragraph(p, entry.subtitle);
    paragraph(p, "Open Learn in the editor to run the lesson actions.");
    std::istringstream body(entry.body);
    std::string line;
    while (std::getline(body, line)) {
      if (line.empty() || line[0] == '!') continue;
      if (line[0] == '#') p.ui.label(p.layout.row(), line.substr(1), p.ui.theme.text_bright);
      else paragraph(p, line);
    }
  }
};
}  // namespace

bool read_preferences(Store &out, std::string_view profile) {
  Profile source;
  if (!source.load(profile)) return false;
  out = std::move(source.data);
  return true;
}

export_preferences::Preferences export_defaults(const Store &settings) {
  return {{settings.get("texture_resolution"), settings.get("texture_format"), settings.get("texture_compression")},
          {settings.get("lightmap_resolution"), settings.get("lightmap_format"), settings.get("lightmap_compression")}};
}

bool apply_defaults(const Store &defaults, Store &new_project) {
  auto next = new_project;
  for (auto key : defaults_keys)
    if (defaults.has_override(key) && !next.set(key, defaults.get(key))) return false;
  new_project = std::move(next);
  return true;
}

DrawPage preferences_page() {
  return [settings = Settings{}, learn = Learn{}](Page &p) mutable {
    if (p.section == Section::Settings) settings.draw(p);
    else if (p.section == Section::Learn) learn.draw(p);
  };
}

}  // namespace bl::hub
