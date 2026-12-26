// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/interface/a126_interface_panel.h"

namespace {
using namespace bl::artist126::ui126;

struct PanelFixture {
  const std::string panel;
  const std::vector<Control> controls;
  WorkspaceLayout preferences;
  PanelState state;
  Mode mode = Mode::Simple;
  ui::Context context;
  Image image;
  double time = 0.0;

  PanelFixture(std::string panel_key, std::vector<Control> actions)
      : panel(std::move(panel_key)), controls(std::move(actions)) {
    image.resize(420, 640);
    context.record_buttons = true;
  }

  PanelResult frame(const ui::Input &input = {}) {
    context.in = input;
    context.begin_frame(&image, time += 0.1);
    ui::Layout layout{{10, 10, 400, 620}, 10};
    auto result = draw_panel(context, layout, state, mode, preferences, "test-workspace", panel, controls);
    context.end_frame();
    return result;
  }

  Recti rect(const std::string &label) const {
    const auto it = context.button_rects.find(label);
    return it == context.button_rects.end() ? Recti{} : it->second;
  }

  PanelResult pointer(const Recti &rect, bool press, bool cancelled = false) {
    ui::Input input;
    input.mx = rect.x + rect.w / 2;
    input.my = rect.y + rect.h / 2;
    input.pressed[0] = input.down[0] = press;
    input.released[0] = !press;
    input.cancelled = cancelled;
    return frame(input);
  }

  PanelResult click(const std::string &label) {
    const auto target = rect(label);
    CHECK(!target.empty());
    CHECK(pointer(target, true).activated.empty());
    return pointer(target, false);
  }
};
}  // namespace

void test_a126_interface_panel() {
  test("1.2.6 panels: common actions use compact labels and reveal inline help across eight surface fixtures", [] {
    const struct {
      const char *panel, *id, *label, *help;
    } surfaces[] = {
        {"materials", "material.apply", "Apply", "Apply the material to the selected faces"},
        {"lighting", "light.add", "Add light", "Add a light to this scene"},
        {"baking", "bake.queue", "Queue bake", "Queue a lightmap bake for this scene"},
        {"live-link", "link.connect", "Connect", "Connect to the configured receiver"},
        {"git", "git.status", "Status", "Refresh project repository status"},
        {"inspector", "inspect.pick", "Pick object", "Choose a target from the scene"},
        {"notifications", "notice.open", "Open", "Open the activity that generated this notification"},
        {"dialogs", "dialog.confirm", "Confirm", "Apply the pending selection"},
    };

    for (const auto &surface : surfaces) {
      const std::string help = surface.help;
      PanelFixture fixture(surface.panel, {{surface.id, surface.label, help},
                                          {"next", "Preview", {}},
                                          {"options", "Options", "Adjust optional settings", true},
                                          {"retry", "Retry", "Reconnect or try again", true, true},
                                          {"locked", "Unavailable", "Waiting for a resource", true, true, false}});
      CHECK(fixture.preferences.set_hidden("test-workspace", surface.panel, "retry", true));
      fixture.frame();
      const Recti primary = fixture.rect(surface.label);
      CHECK(!primary.empty());
      CHECK(fixture.rect("Options").empty());
      CHECK(!fixture.rect("Retry").empty());
      CHECK(!fixture.rect("Unavailable").empty());
      const auto reason = fixture.context.disabled_reasons.find("Unavailable");
      CHECK(reason != fixture.context.disabled_reasons.end() && reason->second == "Waiting for a resource");
      const int collapsed_gap = fixture.rect("Preview").y - primary.bottom();

      // A real hover keeps the quiet explanation available before Details opens.
      ui::Input hover;
      hover.mx = primary.x + primary.w / 2;
      hover.my = primary.y + primary.h / 2;
      for (int frame = 0; frame < 8; ++frame) fixture.frame(hover);
      CHECK(fixture.context.tooltip_text_for_test() == help);
      CHECK(fixture.click(surface.label).activated == surface.id);

      CHECK(fixture.click("Show details").activated.empty());
      CHECK(fixture.state.expanded);
      fixture.frame();
      CHECK(!fixture.rect("Options").empty());
      CHECK(fixture.rect("Preview").y - fixture.rect(surface.label).bottom() > collapsed_gap);
      CHECK(fixture.click("Retry").activated == "retry");
      CHECK(fixture.click("Hide details").activated.empty());
      fixture.frame();
      CHECK(fixture.rect("Options").empty());

      CHECK(fixture.click("Simple").mode_changed);
      CHECK(fixture.mode == Mode::Advanced);
      fixture.frame();
      CHECK(!fixture.rect("Options").empty());
      CHECK(!fixture.rect("Retry").empty());
    }
  });

  test("1.2.6 panels: disabled, cancelled and dragged-out actions never dispatch", [] {
    PanelFixture fixture("dialogs", {{"confirm", "Confirm", {}},
                                    {"locked", "Unavailable", "Waiting for a resource", false, true, false}});
    fixture.frame();
    const Recti confirm = fixture.rect("Confirm");
    const Recti disabled = fixture.rect("Unavailable");
    CHECK(!confirm.empty() && !disabled.empty());
    CHECK(fixture.pointer(disabled, true).activated.empty());
    CHECK(!fixture.context.in.pressed[0]);
    CHECK(fixture.pointer(disabled, false).activated.empty());

    CHECK(fixture.pointer(confirm, true).activated.empty());
    CHECK(fixture.pointer(confirm, false, true).activated.empty());
    CHECK(fixture.pointer(confirm, false).activated.empty());

    CHECK(fixture.pointer(confirm, true).activated.empty());
    CHECK(fixture.pointer(disabled, false).activated.empty());
    CHECK(fixture.click("Confirm").activated == "confirm");
  });

  test("1.2.6 panels: Customize pins an advanced action and Restore defaults removes the pin", [] {
    PanelFixture fixture("materials", {{"options", "Options", "Tune the material", true}});
    fixture.frame();
    CHECK(fixture.rect("Options").empty());
    fixture.click("Customize");
    fixture.frame();
    CHECK(fixture.state.customizing);
    CHECK(fixture.click("Pin").layout_changed);
    fixture.frame();
    fixture.click("Done");
    fixture.frame();
    CHECK(!fixture.rect("Options").empty());

    fixture.click("Customize");
    fixture.frame();
    CHECK(fixture.click("Restore defaults").layout_changed);
    fixture.frame();
    fixture.click("Done");
    fixture.frame();
    CHECK(fixture.rect("Options").empty());
  });
}
