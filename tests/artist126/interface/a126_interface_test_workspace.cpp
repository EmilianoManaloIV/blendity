// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/interface/a126_interface_workspace.h"

namespace {
using namespace bl::artist126::ui126;

std::vector<std::string> ordered_ids(const WorkspaceLayout &layout, const std::string &workspace,
                                     const std::string &panel, const std::vector<Control> &controls) {
  std::vector<std::string> ids;
  for (const Control *control : layout.ordered(workspace, panel, controls)) ids.push_back(control->id);
  return ids;
}
}  // namespace

void test_a126_interface_workspace() {
  test("1.2.6 workspaces: pin, hide, show, move and restore are independent per workspace and panel", [] {
    const std::vector<Control> controls{{"apply", "Apply", {}}, {"preview", "Preview", {}}, {"bake", "Bake", {}}};
    const std::vector<std::string> defaults{"apply", "preview", "bake"};
    const std::vector<std::string> reordered{"apply", "bake", "preview"};
    WorkspaceLayout layout;

    CHECK(layout.load({}));
    CHECK(layout.save().empty());
    CHECK(ordered_ids(layout, "materials", "actions", controls) == defaults);
    CHECK(layout.set_pinned("materials", "actions", "bake", true));
    CHECK(layout.set_hidden("materials", "actions", "bake", true));
    CHECK(layout.pinned("materials", "actions", "bake"));
    CHECK(layout.hidden("materials", "actions", "bake"));
    CHECK(layout.set_hidden("materials", "actions", "bake", false));
    CHECK(!layout.hidden("materials", "actions", "bake"));
    CHECK(layout.pinned("materials", "actions", "bake"));
    CHECK(layout.move("materials", "actions", controls, "bake", -1));
    CHECK(ordered_ids(layout, "materials", "actions", controls) == reordered);
    CHECK(ordered_ids(layout, "lighting", "actions", controls) == defaults);
    CHECK(ordered_ids(layout, "materials", "inspector", controls) == defaults);

    CHECK(layout.set_hidden("lighting", "actions", "bake", true));
    CHECK(layout.set_pinned("materials", "inspector", "preview", true));
    CHECK(!layout.pinned("lighting", "actions", "bake"));
    CHECK(layout.reset("materials", "actions"));
    CHECK(!layout.pinned("materials", "actions", "bake"));
    CHECK(ordered_ids(layout, "materials", "actions", controls) == defaults);
    CHECK(layout.hidden("lighting", "actions", "bake"));
    CHECK(layout.pinned("materials", "inspector", "preview"));
  });

  test("1.2.6 workspaces: a fresh layout restores saved control preferences by stable ID", [] {
    const std::string workspace = "My \"look-dev\"";
    const std::string panel = "tools\\materials";
    std::vector<Control> controls{{"apply", "Apply", {}}, {"preview", "Preview", {}}, {"bake", "Bake", {}}};
    WorkspaceLayout before;
    CHECK(before.set_pinned(workspace, panel, "bake", true));
    CHECK(before.set_hidden(workspace, panel, "preview", true));
    CHECK(before.move(workspace, panel, controls, "bake", -1));
    const std::string saved = before.save();
    CHECK(!saved.empty());

    WorkspaceLayout restarted;
    CHECK(restarted.load(saved));
    CHECK(restarted.save() == saved);
    CHECK(restarted.pinned(workspace, panel, "bake"));
    CHECK(restarted.hidden(workspace, panel, "preview"));
    controls[1].label = "Viewport preview";
    controls.push_back({"new", "New tool", {}});
    const std::vector<std::string> reordered{"apply", "bake", "preview", "new"};
    CHECK(ordered_ids(restarted, workspace, panel, controls) == reordered);

    const Control absent = controls[1];
    controls.erase(controls.begin() + 1);
    const std::vector<std::string> available{"apply", "bake", "new"};
    CHECK(ordered_ids(restarted, workspace, panel, controls) == available);
    controls.push_back(absent);
    CHECK(ordered_ids(restarted, workspace, panel, controls) == reordered);
    CHECK(restarted.hidden(workspace, panel, "preview"));
  });

  test("1.2.6 workspaces: corrupt preferences and impossible moves preserve the current layout", [] {
    const std::vector<Control> controls{{"apply", "Apply", {}}, {"preview", "Preview", {}}};
    WorkspaceLayout layout;
    CHECK(layout.set_pinned("materials", "actions", "apply", true));
    const std::string saved = layout.save();

    WorkspaceLayout replacement;
    CHECK(replacement.set_hidden("lighting", "actions", "preview", true));
    const std::string valid = replacement.save();
    for (const std::string &corrupt : {std::string("unsupported version\n"), valid.substr(0, valid.size() - 1),
                                       valid + "trailing data\n"}) {
      CHECK(!layout.load(corrupt));
      CHECK(layout.save() == saved);
      CHECK(!layout.hidden("lighting", "actions", "preview"));
    }
    CHECK(!layout.move("materials", "actions", controls, "apply", -1));
    CHECK(!layout.move("materials", "actions", controls, "missing", 1));
    CHECK(!layout.set_pinned("", "actions", "apply", true));
    CHECK(layout.save() == saved);
  });
}
