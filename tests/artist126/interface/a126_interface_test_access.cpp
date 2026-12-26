// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/interface/a126_interface_access.h"

namespace {
using namespace bl::artist126::ui126;

struct AccessFixture {
  ui::Context context;
  WorkspaceLayout preferences;
  std::string panel = "accessible-panel";
  PanelState state;
  Mode mode;
  Image image;
  Recti area;
  double time = 0.0;
  std::vector<Control> controls;

  AccessFixture(Mode initial_mode, const ui::Theme &theme, int scale, int width, std::vector<Control> actions)
      : mode(initial_mode), area{8 * scale, 8 * scale, width * scale, 580 * scale}, controls(std::move(actions)) {
    context.theme = theme;
    context.scale = float(scale);
    context.font.set_pixel_height(13.0f * scale);
    context.record_buttons = true;
    image.resize(540 * scale, 600 * scale);
  }

  PanelResult frame(const ui::Input &input = {}) {
    context.in = input;
    std::fill(image.pixels.begin(), image.pixels.end(), context.theme.panel);
    context.begin_frame(&image, time += 0.1);
    ui::Layout layout{area, area.y, 0, context.row_h(), context.px(2)};
    const auto result = draw_accessible_panel(context, layout, state, mode, preferences, "test-workspace",
                                              panel, controls);
    context.end_frame();
    return result;
  }

  Recti rect(const std::string &label) const {
    const auto it = context.button_rects.find(label);
    return it == context.button_rects.end() ? Recti{} : it->second;
  }

  PanelResult key(platform::Key key, int mods = 0) {
    ui::Input input;
    input.key_pressed[key] = input.key_down[key] = true;
    input.key_mods[key] = input.mods = mods;
    return frame(input);
  }

  static ui::Input hover(const Recti &rect) {
    ui::Input input;
    input.mx = rect.x + rect.w / 2;
    input.my = rect.y + rect.h / 2;
    return input;
  }
};

void check_accessible_panel(Mode mode, const ui::Theme &base, int scale, int width) {
  using namespace platform;
  const std::string long_label = "Select the high resolution shaded mesh from the active material library preview";
  AccessFixture fixture(mode, base, scale, width, {{"select", long_label, {}},
                                                   {"locked", "Read only", "Resource is not writable", true, true, false},
                                                   {"retry", "Retry", "Recover the connection", true, true},
                                                   {"tune", "Tune", "Adjust optional settings", true}});
  CHECK(fixture.preferences.set_hidden("test-workspace", "accessible-panel", "retry", true));
  fixture.frame();

  const Recti action = fixture.rect(long_label);
  const Recti recovery = fixture.rect("Retry");
  CHECK(!action.empty() && !recovery.empty());
  CHECK(fixture.area.contains(action.x, action.y) && fixture.area.contains(action.right() - 1, action.bottom() - 1));
  CHECK(action.h >= 16 * scale);
  CHECK(fixture.rect("Tune").empty() == (mode == Mode::Simple));
  CHECK(fixture.context.theme.button_hover == base.button_hover && fixture.context.theme.text_dim == base.text_dim);

  // The editor keeps bare Tab until focus enters the panel through its usual window-focus route.
  CHECK(fixture.key(KEY_TAB).activated.empty());
  CHECK(fixture.context.in.chord(KEY_TAB, 0));
  fixture.context.focus_first_in(action);
  fixture.frame();
  CHECK(fixture.context.focus_rect_for_test() == action);
  CHECK(fixture.context.tooltip_text_for_test() == long_label);

  if (!action.empty()) {
    const int x = action.x + action.w / 2;
    const int y = action.y - scale;
    const auto outline = fixture.image.row(y)[x];
    CHECK(ui::contrast_ratio(outline, base.panel) >= 3.0);
  }

  CHECK(fixture.key(KEY_S, MOD_CTRL).activated.empty());
  CHECK(fixture.context.in.chord(KEY_S, MOD_CTRL));
  CHECK(fixture.key(KEY_ENTER, MOD_CTRL).activated.empty());
  CHECK(fixture.context.in.chord(KEY_ENTER, MOD_CTRL));
  CHECK(fixture.key(KEY_SPACE, MOD_SHIFT).activated.empty());
  CHECK(fixture.context.in.chord(KEY_SPACE, MOD_SHIFT));
  CHECK(fixture.key(KEY_ENTER).activated == "select");
  CHECK(!fixture.context.in.key_pressed[KEY_ENTER]);
  CHECK(fixture.key(KEY_TAB).activated.empty());
  CHECK(fixture.context.focus_rect_for_test() == recovery);
  CHECK(fixture.key(KEY_SPACE).activated == "retry");
  CHECK(fixture.key(KEY_TAB, MOD_SHIFT).activated.empty());
  fixture.frame();
  CHECK(fixture.context.focus_rect_for_test() == action);
  CHECK(fixture.key(KEY_ESCAPE).activated.empty());
  CHECK(!fixture.context.has_focus());

  const auto over = AccessFixture::hover(action);
  for (int frame = 0; frame < 8; ++frame) fixture.frame(over);
  CHECK(fixture.context.tooltip_text_for_test() == long_label);
  auto press = AccessFixture::hover(recovery);
  press.pressed[0] = press.down[0] = true;
  CHECK(fixture.frame(press).activated.empty());
  auto release = AccessFixture::hover(recovery);
  release.released[0] = release.cancelled = true;
  CHECK(fixture.frame(release).activated.empty());
  CHECK(fixture.frame(press).activated.empty());
  release.cancelled = false;
  CHECK(fixture.frame(release).activated == "retry");
}
}  // namespace

void test_a126_interface_access() {
  test("1.2.6 accessibility: five themes keep text and focus visible in every panel action state", [] {
    for (const char *name : ui::kThemeNames) {
      const auto base = ui::theme_named(name);
      const auto theme = accessible_theme(base);
      CHECK(ui::contrast_ratio(theme.text, theme.panel) >= 4.5);
      CHECK(ui::contrast_ratio(theme.text_dim, theme.strip) >= 4.5);
      CHECK(ui::contrast_ratio(theme.text_bright, theme.button) >= 4.5);
      CHECK(ui::contrast_ratio(theme.text_bright, theme.button_hover) >= 4.5);
      CHECK(ui::contrast_ratio(theme.text_bright, theme.button_active) >= 4.5);
      CHECK(ui::contrast_ratio(theme.focus, theme.button) >= 3.0);
    }
  });

  for (const char *theme : ui::kThemeNames) {
    for (const Mode mode : {Mode::Simple, Mode::Advanced}) {
      const std::string name = std::string("1.2.6 accessibility: narrow and wide keyboard/pointer routes in ") +
                               theme + (mode == Mode::Simple ? " Simple" : " Advanced");
      test(name.c_str(), [=] {
        for (const int scale : {1, 2})
          for (const int width : {96, 400})
            check_accessible_panel(mode, ui::theme_named(theme), scale, width);
      });
    }
  }

  test("1.2.6 accessibility: a replacement at the removed action's position cannot inherit Enter", [] {
    using namespace platform;
    AccessFixture fixture(Mode::Simple, ui::theme_named(ui::kThemeNames[0]), 1, 240,
                          {{"previous", "Open", {}}, {"retry", "Retry", {}, true, true}});
    fixture.frame();
    const Recti original = fixture.rect("Open");
    fixture.context.focus_first_in(original);
    fixture.frame();
    CHECK(fixture.context.focus_rect_for_test() == original);

    // The label and position can be reused, while the command ID changes with the underlying resource.
    fixture.controls[0].id = "replacement";
    CHECK(fixture.key(KEY_ENTER).activated.empty());
    CHECK(!fixture.context.has_focus());
    CHECK(fixture.rect("Open") == original);
    fixture.context.focus_first_in(fixture.rect("Retry"));
    fixture.frame();
    CHECK(fixture.key(KEY_ENTER).activated == "retry");
  });

  test("1.2.6 accessibility: Lighting discloses Open Render and Enter activates it", [] {
    using namespace platform;
    AccessFixture fixture(Mode::Simple, ui::theme_named(ui::kThemeNames[0]), 1, 240,
                          {{"render", "Open Render", "Inspect the camera output and render settings.", true}});
    fixture.panel = "lighting";
    fixture.frame();
    CHECK(fixture.rect("Open Render").empty());
    fixture.context.focus_first_in(fixture.rect("Show details"));
    fixture.frame();
    CHECK(fixture.key(KEY_ENTER).activated.empty());
    fixture.frame();
    CHECK(!fixture.rect("Open Render").empty());
    fixture.context.focus_first_in(fixture.rect("Open Render"));
    fixture.frame();
    CHECK(fixture.context.focus_rect_for_test() == fixture.rect("Open Render"));
    CHECK(fixture.key(KEY_ENTER).activated == "render");
  });

  test("1.2.6 accessibility: material action IDs and saved preferences survive a dock resize", [] {
    using namespace platform;
    const std::string workspace = "test-workspace";
    const std::string panel = "materials";
    const std::string assign = "Assign to Selection";
    const std::string edit_uvs = "Edit UVs";
    AccessFixture fixture(Mode::Simple, ui::theme_named(ui::kThemeNames[0]), 1, 96,
                          {{"assign", assign, "Replace Slot 0 on selected meshes"},
                           {"uv", edit_uvs, "Edit UVs for faces using this material"}});
    fixture.panel = panel;
    const auto activate = [&](const std::string &label) {
      CHECK(!fixture.rect(label).empty());
      fixture.context.focus_first_in(fixture.rect(label));
      fixture.frame();
      return fixture.key(KEY_ENTER).activated;
    };

    fixture.frame();
    CHECK(activate(assign) == "assign");
    CHECK(activate(edit_uvs) == "uv");

    WorkspaceLayout saved;
    CHECK(saved.set_hidden(workspace, panel, "assign", true));
    CHECK(saved.set_pinned(workspace, panel, "uv", true));
    CHECK(fixture.preferences.load(saved.save()));
    fixture.frame();
    CHECK(fixture.rect(assign).empty());
    CHECK(!fixture.rect(edit_uvs).empty());
    CHECK(fixture.context.focus_rect_for_test() == fixture.rect(edit_uvs));
    const Recti narrow = fixture.rect(edit_uvs);

    fixture.area.w = 700;
    fixture.image.resize(720, 600);
    fixture.frame();
    const Recti wide = fixture.rect(edit_uvs);
    CHECK(wide.w > narrow.w);
    CHECK(fixture.rect(assign).empty());
    CHECK(fixture.preferences.save() == saved.save());
    CHECK(fixture.context.focus_rect_for_test() == wide);
    CHECK(fixture.key(KEY_ENTER).activated == "uv");

    CHECK(activate("Customize").empty());
    fixture.frame();
    CHECK(fixture.state.customizing);
    CHECK(!fixture.rect("Unpin").empty());
    CHECK(!fixture.rect("Show").empty());
    fixture.context.focus_first_in(fixture.rect("Restore defaults"));
    fixture.frame();
    CHECK(fixture.key(KEY_ENTER).layout_changed);
    CHECK(fixture.preferences.save().empty());
    fixture.frame();
    CHECK(activate("Done").empty());
    fixture.frame();
    CHECK(activate(assign) == "assign");
    CHECK(activate(edit_uvs) == "uv");
  });
}
