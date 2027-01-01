// SPDX-License-Identifier: GPL-2.0-or-later
#include "hub_shell.h"
#include "editor.h"
#include "report_views.h"
#include "hub_appearance.h"
#include <cstdlib>

#include "common_controls.h"
#include "hub_open.h"
#include "hub_shell_recovery.h"

#include <algorithm>
#include <filesystem>
#include <iterator>
#include <memory>

namespace bl::hub {
namespace {

constexpr const char *titles[] = {"Projects", "New Project", "GitHub", "Live Link",
                                  "Recovery", "Installations", "Settings", "Learn", "Crash Reports"};
constexpr int count = int(std::size(titles));
constexpr KeyChord focus_key{platform::KEY_F6, 0};
constexpr ui::Icon icons[] = {ui::Icon::Folder, ui::Icon::Plus, ui::Icon::Globe, ui::Icon::Local,
                              ui::Icon::File, ui::Icon::Grid, ui::Icon::Gear, ui::Icon::Book, ui::Icon::File};

// Editor::process_events depends on a live scene and tools. Only translate window input here.
bool input(ui::Context &u, const std::vector<platform::Event> &events) {
  using namespace platform;
  auto &in = u.in;
  in.pmx = in.mx;
  in.pmy = in.my;
  in.text.clear();
  in.dropped.clear();
  in.wheel_x = in.wheel_y = 0;
  in.cancelled = false;
  for (int i = 0; i < 3; ++i) in.pressed[i] = in.released[i] = in.double_clicked[i] = false;
  std::fill(std::begin(in.key_pressed), std::end(in.key_pressed), false);
  for (const auto &e : events) {
    switch (e.type) {
      case EventType::Quit: return false;
      case EventType::FocusLost:
        in = ui::Input{};
        u.clear_active();
        break;
      case EventType::MouseMove:
      case EventType::MouseDown:
      case EventType::MouseUp:
      case EventType::Wheel:
        in.mx = e.x;
        in.my = e.y;
        in.mods = e.mods;
        in.touch = e.pointer == Pointer::Touch;
        in.wheel_x += e.wheel_x;
        in.wheel_y += e.wheel_y;
        if (e.button < 0 || e.button >= 3) break;
        if (e.type == EventType::MouseDown) in.down[e.button] = in.pressed[e.button] = true;
        if (e.type == EventType::MouseUp) {
          in.down[e.button] = false;
          in.released[e.button] = !e.cancel;
          if (e.cancel) in.cancelled = true, u.clear_active();
        }
        break;
      case EventType::KeyDown:
      case EventType::KeyUp:
        if (e.key <= KEY_NONE || e.key >= KEY_COUNT) break;
        in.mods = e.mods;
        in.key_down[e.key] = e.type == EventType::KeyDown;
        if (in.key_down[e.key]) {
          in.key_pressed[e.key] = true;
          in.key_mods[e.key] = e.mods;
        }
        break;
      case EventType::Text: append_utf8(in.text, e.codepoint); break;
      case EventType::Drop:
        in.dropped.insert(in.dropped.end(), e.paths.begin(), e.paths.end());
        in.drop_x = e.x;
        in.drop_y = e.y;
        break;
      default: break;
    }
  }
  return true;
}

Recti navigation(ui::Context &u, Shell &shell, int width, int height) {
  const int gap = u.px(6), row = u.row_h() + gap;
  int rail = u.px(172);
  for (auto title : titles) rail = std::max(rail, u.font.text_width(title) + row + 5 * gap);
  const bool compact = width < rail + u.px(420) || height < (count + 2) * (row + gap);
  const Recti nav = compact ? Recti{0, 0, width, row + gap * 2} : Recti{0, 0, rail, height};
  u.canvas.fill_rect(nav, u.theme.tabbar);
  if (!u.any_popup_open() && u.in.chord(focus_key.key, focus_key.mods)) {
    const auto focus = u.focus_rect();
    u.focus_first_in(!focus.empty() && nav.contains(focus.x, focus.y)
                         ? (compact ? Recti{0, nav.h, width, height - nav.h} : Recti{rail, 0, width - rail, height})
                         : nav);
  }
  int current = int(shell.section);
  if (compact) {
    if (u.combo(u.id("Hub sections"), {gap, gap, width - gap * 2, row}, current, titles, count))
      shell.navigate(Section(current));
    return {0, nav.h, width, height - nav.h};
  }

  u.label({gap * 2, gap, rail - gap * 4, row}, "Blendity Hub", u.theme.text_bright);
  for (int i = 0; i < count; ++i) {
    Recti r{gap, gap + (row + gap) * (i + 1), rail - gap * 2, row};
    if (u.button(r, titles[i], current == i, icons[i])) shell.navigate(Section(i));
    if (current == i) u.canvas.fill_rect({0, r.y, u.px(3), row}, u.theme.link);
  }
  u.label({gap * 2, height - row - gap, rail - gap * 4, row}, chord_text(focus_key) + "   Switch focus", u.theme.text);
  u.label({rail + 2 * gap, gap, width - rail - 4 * gap, row}, titles[int(shell.section)], u.theme.text_bright);
  return {rail, row + gap * 2, width - rail, height - row - gap * 2};
}

}  // namespace

void Shell::navigate(Section destination) {
  if (int(destination) < 0 || int(destination) >= count) return;
  section = destination;
  error.clear();
}

void Shell::resolve(const startup::Dispatch &dispatch) {
  if (!target) return;
  mesh_review.reset();
  error.clear();
  if (dispatch.prompt != startup::Prompt::None) {
    request = *target;
    request.review.reset();
    request.project = dispatch.result.project;
    request.scene = dispatch.result.scene;
    navigate(dispatch.prompt == startup::Prompt::Recovery ? Section::Recovery : Section::Installations);
  } else if (dispatch.result.action == startup::Action::Error) {
    error = dispatch.error.empty() ? "Could not open this project. Check its location and try again." : dispatch.error;
  } else if (dispatch.result.action != startup::Action::Cancel) {
    result = dispatch.result;
    if (target->review && result->action == startup::Action::Open &&
        std::filesystem::u8path(result->project) == std::filesystem::u8path(target->review->project) &&
        std::filesystem::u8path(result->scene) == std::filesystem::u8path(target->review->file))
      mesh_review = *target->review;
  }
  reveal_message = !error.empty() || dispatch.prompt != startup::Prompt::None;
  target.reset();
}

void Page::navigate(Section destination) {
  shell.navigate(destination);
  ui.redraw = true;
}

bool Shell::can_open(const std::string &project, const std::string &scene) {
  namespace disk = std::filesystem;
  const auto active = writing.lock();
  if (!active) return true;
  auto overlaps = [&](const std::string &name) {
    if (name.empty()) return false;
    try {
      const auto root = disk::canonical(disk::u8path(*active));
      auto path = disk::canonical(disk::u8path(name));
      for (;;) {
        if (disk::equivalent(path, root)) return true;
        if (path == path.root_path()) return false;
        path = path.parent_path();
      }
    } catch (const std::exception &) {
      // Clone creation or checkout can temporarily remove a requested path.
      return true;
    }
  };
  if (!overlaps(project) && !overlaps(scene)) return true;
  error = "GitHub is updating project files. Wait for it to finish, then open the project again.";
  reveal_message = true;
  return false;
}

void Page::open(const startup::Request &target) {
  if (shell.result || shell.target) return;
  if (!shell.can_open(target.project, target.scene)) {
    ui.redraw = true;
    return;
  }
  shell.target = target;
  if (shell.target->scale == 0) shell.target->scale = request.scale;
  if (shell.target->layout.empty()) shell.target->layout = request.layout;
}

void Page::finish(const startup::Result &validated) {
  if (shell.target || shell.result) return;
  if (validated.action == startup::Action::Open && !shell.can_open(validated.project, validated.scene)) {
    ui.redraw = true;
    return;
  }
  shell.result = validated;
}

bool Page::advanced_toggle() {
  return ui.foldout(layout.row(), "Advanced settings", advanced);
}

bool Shell::frame(ui::Context &u, Image &image, const std::vector<platform::Event> &events,
                  const DrawPage &draw, platform::Window *window) {
  if (!input(u, events)) return false;
  u.begin_frame(&image, now_seconds());
  u.canvas.fill_rect({0, 0, image.width, image.height}, u.theme.panel);
  if (int(section) < 0 || int(section) >= count) navigate(Section::Projects);
  const Section previous = section;
  if (image.width >= u.px(64) && image.height >= u.row_h() + u.px(20)) {
    const Recti body = navigation(u, *this, image.width, image.height);
    const int i = int(section);
    u.push_id(titles[i]);
    const int pad = u.px(12);
    if (reveal_message) {
      u.scroll_to(u.id("Page"), 0);
      reveal_message = false;
    }
    const int offset = u.begin_scroll(u.id("Page"), body, heights[i]);
    Recti area{body.x + pad, body.y, body.w - 2 * pad - u.px(10), body.h};
    ui::Layout layout{area, area.y - offset + pad, 0, u.row_h() + u.px(4), u.px(5)};
    if (!error.empty()) ui::common::status(u, layout, ui::common::Status::Error, error);
    Page page{u, layout, section, expanded[i], request, window, *this};
    draw(page);
    const int full = layout.y + offset - area.y + pad;
    if (full != heights[i]) u.redraw = true;
    heights[i] = full;
    u.end_scroll();
    u.pop_id();
  }
  u.end_frame();
  if (previous != section) u.redraw = true;
  return true;
}

}  // namespace bl::hub

namespace bl::startup {
namespace {

hub::Section initial_section(Prompt prompt) {
  if (prompt == Prompt::Recovery) return hub::Section::Recovery;
  if (prompt == Prompt::Installations) return hub::Section::Installations;
  return hub::Section::Projects;
}

struct HubDisplay {
  hub::Appearance settings;
  std::string folder, original;
  bool reset = false;

  HubDisplay() {
    const char *env = std::getenv("BLENDITY_PREFS_DIR");
    const std::string base = env ? std::string(env) : fs::join(fs::home_dir(), ".blendity");
    if (!base.empty()) {
      folder = fs::join(base, "Hub");
      fs::read_prefix(fs::join(folder,"window.txt"), 256, original);
      settings = hub::Appearance::decode(original);
    }
  }

  void restore(platform::Window *window) {
    auto &s = settings;
    if (platform::hub_maximized(window)) platform::hub_maximize(window, false);
    s.fit(platform::monitors());
    platform::set_window_rect(window,s.x,s.y,s.width,s.height);
    if (s.maximized) platform::hub_maximize(window, true);
    reset = false;
  }

  void observe(platform::Window *window) {
    auto &s = settings;
    s.maximized = platform::hub_maximized(window);
    if (s.maximized) return;
    int x, y, w, h;
    platform::get_window_rect(window,x,y,w,h);
    if (w >= 240 && h >= 160 && x > -30000 && y > -30000)
      s.x = x, s.y = y, s.width = w, s.height = h;
  }

  void controls(hub::Page &page) {
    auto &u = page.ui;
    auto &layout = page.layout;
    u.label(layout.row(), "Hub appearance", u.theme.text_bright);
    static const char *labels[] = {"Follow display", "75%", "90%", "100%", "110%", "125%", "150%", "175%", "200%", "250%", "300%", "400%"};
    static constexpr int levels[] = {0,75,90,100,110,125,150,175,200,250,300,400};
    int current = 0;
    for (int i = 0; i < int(std::size(levels)); ++i)
      if (levels[i] == settings.percent) current = i;
    u.label(layout.row(), "Text and control size");
    if (u.combo(u.id("Hub scale"), layout.row(), current, labels, int(std::size(levels)))) {
      settings.percent = levels[current];
      u.redraw = true;
    }
    if (settings.percent && settings.percent > int(u.scale*100+.5f))
      u.label(layout.row(), "Enlarge window for full scale");
    if (u.button(layout.row(), "Reset Hub Size and Scale")) {
      settings = {};
      reset = true;
      u.redraw = true;
    }
  }

  ~HubDisplay() {
    const std::string data = settings.encode();
    if (!folder.empty() && original != data && fs::make_dirs(folder))
      fs::write_file(fs::join(folder,"window.txt"),data);
  }
};

hub::DrawPage pages(HubDisplay &display, Prompt initial) {
  using namespace hub;
  // Shared factories retain the same state across their two views.
  return [&display, initial, projects = projects_page(), create = creation_page(), github = github_page(),
          link = live_link_page(), recover = std::make_shared<closed_scene::Binding>(), prefs = preferences_page()](Page &p) {
    if (p.section != Section::Reports && reports::visible()) reports::close();
    switch (p.section) {
      case Section::Projects: projects(p); break;
      case Section::NewProject:
      case Section::Installations: create(p); break;
      case Section::GitHub: github(p); break;
      case Section::LiveLink: link(p); break;
      case Section::Recovery: recover->draw(p); break;
      case Section::Settings: display.controls(p); prefs(p); break;
      case Section::Learn: prefs(p); break;
      case Section::Reports:
        if (!reports::visible()) reports::open();
        reports::draw(p.ui, p.layout.row(std::max(1, p.layout.area.h - p.ui.px(32))));
        if (!reports::visible()) p.navigate(initial_section(initial));
        break;
    }
  };
}

void set_scale(ui::Context &u, float requested, platform::Window *window) {
  float s = requested > 0 && std::isfinite(requested) ? requested : std::max(1.0f, platform::dpi_scale(window));
  s = std::clamp(s, 0.75f, 4.0f);
  if (u.scale == s && !u.font.source().empty()) return;
  u.scale = s;
  if (u.font.source().empty()) u.font.load_system_ui_font(13.0f * s);
  else u.font.set_pixel_height(13.0f * s);
}

}  // namespace

Result run_prompt(const Request &request, Prompt prompt) {
  using WindowPtr = std::unique_ptr<platform::Window, decltype(&platform::destroy_window)>;
  WindowPtr window(platform::create_window("Blendity Hub", 1024, 720), platform::destroy_window);
  if (!window) return {Action::Error, {}, {}};
  HubDisplay display;
  display.restore(window.get());
  hub::Shell shell;
  shell.request = request;
  shell.navigate(reports::pending() ? hub::Section::Reports : initial_section(prompt));
  ui::Context u;
  u.touch_scroll = true;
  u.clipboard_get = [&] { return platform::get_clipboard(window.get()); };
  u.clipboard_set = [&](const std::string &s) { platform::set_clipboard(window.get(), s); };
  const auto draw = pages(display, prompt);
  Image image;
  std::vector<platform::Event> events;
  bool repaint = true;
  while (!shell.result) {
    events.clear();
    double wait = u.next_wakeup > 0 ? std::clamp(u.next_wakeup - now_seconds(), 0.0, 1.0) : 1.0;
    platform::poll_events_for(window.get(), events, repaint ? 0.0 : wait);
    int w = 0, h = 0;
    platform::get_framebuffer_size(window.get(), w, h);
    if (w <= 0 || h <= 0) {
      for (const auto &e : events) if (e.type == platform::EventType::Quit) return {};
      repaint = false;
      u.next_wakeup = 0;
      continue;
    }
    if (w != image.width || h != image.height) image.resize(w, h);
    if (display.reset) {
      display.restore(window.get());
      repaint = true;
      continue;
    }
    display.observe(window.get());
    const float automatic = request.scale > 0 ? request.scale : std::max(1.f, platform::dpi_scale(window.get()));
    set_scale(u, display.settings.scale(automatic, w, h), window.get());
    if (!shell.frame(u, image, events, draw, window.get())) return {};
    platform::set_cursor(window.get(), u.cursor);
    platform::present(window.get(), image.pixels.data(), w, h);
    repaint = u.redraw || shell.target.has_value() || !events.empty();
    if (shell.target) shell.resolve(dispatch_target(*shell.target));
  }
  return *shell.result;
}

Result run_projects(const Request &request) {
  return run_prompt(request, Prompt::None);
}

}  // namespace bl::startup
