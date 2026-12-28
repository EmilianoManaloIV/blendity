# SPDX-License-Identifier: GPL-2.0-or-later
"""Round 1264 source checks for the Editor callers of the CPU-tested panel."""

from pathlib import Path
import unittest

EDITOR = Path(__file__).resolve().parents[3] / "src" / "editor"


def source(name):
    return " ".join((EDITOR / name).read_text(encoding="utf-8").split())


class EditorLayout(unittest.TestCase):
    def test_lighting_and_material_controls_dispatch_existing_commands(self):
        for file, panel, actions in (
            ("panels.cpp", "lighting", {
                "update": "lighting_update()",
                "preview": 'command(pv ? "lighting preview off" : "lighting preview on")',
                "render": "dock_open(WindowKind::Render)",
            }),
            ("material_window.cpp", "materials", {
                "assign": "assign_material(g, 0, material_selected_)",
                "uv": "uv_edit_material(material_selected_)",
            }),
        ):
            caller = source(file).split(f'workspace_controls(lay, "{panel}",', 1)[1]
            rows, dispatch = caller.split("});", 1)
            for action, command in actions.items():
                with self.subTest(panel=panel, action=action):
                    self.assertIn(f'{{"{action}",', rows)
                    branch = dispatch.split(f'if (action == "{action}")', 1)[1]
                    self.assertIn(command, branch.split(";", 1)[0])
            if panel == "materials":
                self.assertIn('selection_.empty() ? "Select an object', rows)
                self.assertIn('!selection_.empty()', rows)

    def test_workspace_switch_and_failed_save_preserve_local_layout(self):
        body = source("workspaces.cpp").split("Editor::workspace_controls(", 1)[1]
        body = body.split("return result.activated;", 1)[0]
        for key in ("layout", "mode"):
            self.assertIn(f'artist_local_.get(Scope::Workspace, workspace_, "{key}")', body)
            self.assertIn(f'edit_artist_setting(Scope::Workspace, workspace_, "{key}",', body)
        self.assertIn("control_workspace_ != workspace_ || control_bytes_ != bytes", body)
        self.assertIn("control_states_.clear()", body)
        self.assertIn('ui_.button(lay.row(), "Reset unreadable layout") && '
                      '!edit_artist_setting(Scope::Workspace, workspace_, "layout", "", true)', body)
        save = body.split("if (result.layout_changed)", 1)[1]
        self.assertIn('control_valid_ && edit_artist_setting(Scope::Workspace, workspace_, "layout", next', save)
        self.assertIn("control_layout_.load(bytes)", save.split("else", 1)[1])

    def test_same_rect_fallback_excludes_stable_actions_in_both_directions(self):
        panel = source("artist126/interface/a126_interface_panel.cpp")
        self.assertIn("ui.focus_stop(id, rect, ui::Context::StopStable)", panel)
        stop = source("ui.cpp").split("int Context::focus_stop(", 1)[1]
        guard = stop.split("focus_id_ = focus_start_id_ = i;", 1)[0]
        self.assertIn("kind != StopStable", guard)
        self.assertIn("focus_id_ != stable_focus_", guard)
        self.assertIn("stable_focus_ = kind == StopStable ? i : 0", stop)

    def test_keyboard_controls_reach_original_handlers(self):
        for file, key, handler in (
            ("panels.cpp", "inspector.fold", "inspector_fold_all(g, !any_open)"),
            ("editor.cpp", "bake.start", "bake_mesh_maps_start(s)"),
            ("ui_pickers.cpp", "report.copy", "u.clipboard_set(all)"),
            ("toasts.cpp", "notice.", "notice_request(t.notice)"),
            ("livelink_window.cpp", "link.stop", "livelink_stop()"),
            ("livelink_window.cpp", "link.start", "livelink_start(livelink_port_)"),
        ):
            with self.subTest(action=key):
                before, after = source(file).split(f'"{key}"', 1)
                self.assertIn("draw_accessible_control(", before[-120:])
                self.assertIn(handler, after[:600])

    def test_learn_explains_customization_and_selection_search(self):
        lessons = source("lessons.cpp")
        for phrase in ("cmd:window Lighting", "Customize", "Show details",
                       "changes with your selection", "F3", "Quick Favorites"):
            self.assertIn(phrase, lessons)

    def test_placement_switches_are_not_duplicated(self):
        # Modeling owns the switches and may join after this integration branch.
        tools = source("tools_window.cpp")
        for target in ("vertices", "edges", "face centres"):
            self.assertLessEqual(tools.count(f'"Editor placement: {target}"'), 1)


if __name__ == "__main__":
    unittest.main()
