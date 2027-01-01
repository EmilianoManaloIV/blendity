// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/editor/hub_settings.h"

namespace {
struct LocalPreferences {
  std::string previous;
  std::string dir;
  explicit LocalPreferences(const char *name) : dir(fs::join(test_dir(), name)) {
    if (const auto *env = std::getenv("BLENDITY_PREFS_DIR")) previous = env;
    set_env("BLENDITY_PREFS_DIR", dir);
  }
  ~LocalPreferences() { set_env("BLENDITY_PREFS_DIR", previous); }
};

struct PreferencesFrames {
  hub::Shell shell;
  ui::Context ui;
  Image image;
  hub::DrawPage draw = hub::preferences_page();

  explicit PreferencesFrames(hub::Section page = hub::Section::Settings) {
    image.resize(960, 1080);
    ui.record_buttons = true;
    ui.font.load_system_ui_font(13.0f);
    shell.navigate(page);
    frame();
  }

  void frame(std::vector<platform::Event> events = {}) {
    shell.frame(ui, image, events, draw);
  }

  void click(Recti r) {
    CHECK(!r.empty());
    platform::Event e;
    e.x = r.x + r.w / 2;
    e.y = r.y + r.h / 2;
    e.type = platform::EventType::MouseDown;
    frame({e});
    e.type = platform::EventType::MouseUp;
    frame({e});
    frame();
  }

  void choose(const char *current, const char *option, int skip = 0) {
    Recti rect{};
    for (const auto &c : ui.controls) {
      if (std::string_view(c.kind) == "combo" && c.label == current && skip-- == 0) {
        rect = c.r;
        break;
      }
    }
    click(rect);
    click(ui.button_rects[std::string("menu:") + option]);
  }
};
}  // namespace

void test_hub_settings() {
  test("Hub Undo restores the last saved choice and refuses stale profile writes", [] {
    LocalPreferences prefs("hub-settings-undo");
    PreferencesFrames f;
    f.choose("Template", "Engine");
    f.choose("Blockout", "Free");
    f.click(f.ui.button_rects["Undo"]);
    project_settings::Store saved;
    CHECK(hub::read_preferences(saved));
    CHECK(saved.get("lighting") == "engine" && !saved.has_override("placement"));
    CHECK(f.ui.disabled_reasons.count("Undo"));
    f.choose("Blockout", "Editor");
    PreferencesFrames other;
    other.choose("Editor", "Free");
    f.click(f.ui.button_rects["Undo"]);
    CHECK(hub::read_preferences(saved) && saved.get("placement") == "free");
    f.choose("Global", "Unity");
    CHECK(f.ui.disabled_reasons.count("Undo"));
  });

  test("Offline Hub defaults survive reopening and only override chosen new project fields", [] {
    LocalPreferences prefs("hub-settings-defaults");
    project_settings::Store defaults, project;
    CHECK(hub::read_preferences(defaults));
    CHECK(!fs::exists(prefs.dir));
    CHECK(project.set("lighting", "engine"));
    CHECK(project.set("performance", "balanced"));
    PreferencesFrames f;
    f.choose("Template", "Efficient", 1);
    f.choose("Adaptive", "1 GiB");
    f.choose("Local cache", "With the project");
    CHECK(hub::read_preferences(defaults));
    CHECK(hub::apply_defaults(defaults, project));
    CHECK(project.get("performance") == "efficient");
    CHECK(project.get("history_budget_bytes") == "1073741824");
    CHECK(project.get("history_storage") == "project");
    CHECK(project.get("lighting") == "engine");
    CHECK(!f.shell.result && !f.shell.target);
  });

  test("Offline export choices inherit independently across engines, textures and lightmaps", [] {
    LocalPreferences prefs("hub-settings-images");
    PreferencesFrames f;
    f.choose("Inherit", "1024");
    f.choose("Global", "Unity");
    f.choose("Inherit", "PNG", 1);
    f.choose("Inherit", "Uncompressed", 4);
    project_settings::Store global, engine, project;
    CHECK(hub::read_preferences(global));
    CHECK(hub::read_preferences(engine, "Unity"));
    CHECK(!hub::read_preferences(engine, "../Global"));
    auto resolved = export_preferences::resolve(hub::export_defaults(global), project, hub::export_defaults(engine), {}, "");
    CHECK(resolved.texture.resolution == "1024");
    CHECK(resolved.texture.format == "png");
    CHECK(resolved.lightmap.compression == "0");
    CHECK(resolved.texture.compression.empty());
    CHECK(resolved.lightmap.resolution.empty());
    f.choose("PNG", "Inherit");
    CHECK(hub::read_preferences(engine, "Unity"));
    CHECK(engine.get("texture_format").empty());
    CHECK(engine.get("lightmap_compression") == "0");
    CHECK(!project.has_override("texture_resolution"));
  });

  test("Switching local users keeps template overrides separate and resetting restores inheritance", [] {
    LocalPreferences first("hub-settings-user-one");
    PreferencesFrames f;
    f.choose("Template", "Engine");
    project_settings::Store defaults, project;
    CHECK(project.set("lighting", "blendity"));
    {
      LocalPreferences second("hub-settings-user-two");
      CHECK(hub::read_preferences(defaults) && !defaults.has_override("lighting"));
      CHECK(hub::apply_defaults(defaults, project) && project.get("lighting") == "blendity");
      CHECK(!fs::exists(second.dir));
    }
    CHECK(hub::read_preferences(defaults) && defaults.has_override("lighting"));
    CHECK(hub::apply_defaults(defaults, project) && project.get("lighting") == "engine");
    f.choose("Engine", "Template");
    CHECK(hub::read_preferences(defaults) && !defaults.has_override("lighting"));
    CHECK(hub::apply_defaults(defaults, project) && project.get("lighting") == "engine");
  });

  test("Two Hubs preserve newer choices and reject damaged local profiles", [] {
    LocalPreferences prefs("hub-settings-stale");
    PreferencesFrames first, second;
    first.choose("Blockout", "Free");
    second.choose("Blockout", "Editor");
    project_settings::Store saved;
    CHECK(hub::read_preferences(saved));
    CHECK(saved.get("placement") == "free");
    const auto file = fs::join(prefs.dir, "Hub/Global/Blendity.settings");
    CHECK(fs::write_file(file, "damaged"));
    CHECK(!hub::read_preferences(saved));
    CHECK(saved.get("placement") == "free");
    second.click(second.ui.button_rects["Reload saved choices"]);
    std::string raw;
    CHECK(fs::read_file(file, raw) && raw == "damaged");
  });

  test("Learn reads offline tutorials and starts examples without opening a project", [] {
    LocalPreferences prefs("hub-settings-learn");
    PreferencesFrames f(hub::Section::Learn);
    CHECK(lesson_count() > 1);
    f.choose(lesson(0).title, lesson(1).title);
    bool selected = false;
    for (const auto &c : f.ui.controls) selected |= c.label == lesson(1).title;
    CHECK(selected);
    f.click(f.ui.button_rects["Studio example - light a material"]);
    bool studio = false;
    for (const auto &c : f.ui.controls) studio |= c.label == lesson(lesson_index("materials")).title;
    CHECK(studio);
    f.click(f.ui.button_rects["Game example - build a room"]);
    bool room = false;
    for (const auto &c : f.ui.controls) room |= c.label == lesson(lesson_index("rooms")).title;
    CHECK(room);
    f.click(f.ui.button_rects["Start an example in New Project"]);
    CHECK(f.shell.section == hub::Section::NewProject);
    CHECK(!f.shell.result && !f.shell.target);
    CHECK(!fs::exists(prefs.dir));
  });
}
