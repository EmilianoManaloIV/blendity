// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/interface/a126_interface_controls.h"

namespace controls126 = bl::artist126::ui126;

void test_a126_interface_workspace();
void test_a126_interface_panel();
void test_a126_interface_access();

void test_a126_interface() {
  using controls126::Control;
  using controls126::Mode;
  using controls126::next_focus;
  using controls126::visible;

  test("1.2.6 interface: Simple reveals extra controls on demand and keeps critical actions visible", [] {
    const Control common{"material.apply", "Apply", "Apply the material to the selection"};
    const Control advanced{"model.bevel", "Bevel", "Round selected edges", true};
    const Control recovery{"link.retry", "Retry", "Recover the disconnected link", true, true};
    const Control warning{"linked.lock", "Read only", "Reconnect to edit", true, true, false};

    CHECK(visible(common, Mode::Simple, false));
    CHECK(!visible(advanced, Mode::Simple, false));
    CHECK(visible(advanced, Mode::Simple, true));
    CHECK(visible(advanced, Mode::Simple, false, true));
    CHECK(visible(advanced, Mode::Advanced, false));
    for (const Mode mode : {Mode::Simple, Mode::Advanced}) {
      CHECK(!visible(common, mode, true, false, true));
      CHECK(!visible(advanced, mode, true, true, true));
      CHECK(visible(recovery, mode, false, false, true));
      CHECK(visible(warning, mode, false, false, true));
    }
  });

  test("1.2.6 interface: keyboard traversal follows displayed controls, skips unavailable actions and wraps", [] {
    const std::vector<Control> displayed{
        {"link.retry", "Retry", {}, true, true},
        {"linked.lock", "Read only", {}, false, true, false},
        {"material.apply", "Apply", {}},
        {"model.bevel", "Bevel", {}, true},
    };

    CHECK(next_focus(displayed, "") == "link.retry");
    CHECK(next_focus(displayed, "link.retry") == "material.apply");
    CHECK(next_focus(displayed, "material.apply") == "model.bevel");
    CHECK(next_focus(displayed, "model.bevel") == "link.retry");
    CHECK(next_focus(displayed, "link.retry", true) == "model.bevel");
    CHECK(next_focus(displayed, "material.apply", true) == "link.retry");
    CHECK(next_focus(displayed, "removed") == "link.retry");
    CHECK(next_focus(displayed, "linked.lock", true) == "model.bevel");
    CHECK(next_focus({displayed[1]}, "linked.lock").empty());
    CHECK(next_focus({}, "removed", true).empty());
    CHECK(next_focus({displayed[0]}, "link.retry", true) == "link.retry");
  });

  test_a126_interface_workspace();
  test_a126_interface_panel();
  test_a126_interface_access();
}
