# SPDX-License-Identifier: GPL-2.0-or-later
"""Check that recorded widget evidence follows the action to its target."""
from contextlib import redirect_stderr, redirect_stdout
from io import StringIO
from pathlib import Path
import sys
import unittest
from tempfile import TemporaryDirectory
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import test_coverage_map as audit


class EditorInteractionCoverage(unittest.TestCase):
    def test_only_invoked_helpers_and_included_tests_count(self):
        with TemporaryDirectory() as scratch:
            root = Path(scratch)
            main = root / "test_controls_1633.cpp"
            include = root / "test_controls_1633_buttons.inl"
            include.write_text(
                'void run_controls_1633_buttons() {\n'
                '  test("popup", [] {\n'
                '    button1633_click(ed, button1633_preference(ed, "Reset"));\n'
                '    button1633_preference(ed, "Download...");\n'
                '  });\n}\n', encoding="utf-8")
            source = (
                'void actions(Controls &p) {\n'
                '  p.set("field:Shared", b.value, 1);\n'
                '  p.click("Start");\n'
                '}\n'
                'void unused(Controls &p) {\n'
                '  p.click("Unused");\n'
                '}\n'
                'void scale(bool parent) {\n'
                '  p.click(parent ? "Pieces" : "Size");\n'
                '}\n'
                '  test("actions", [] {\n'
                '    actions(p);\n'
                '    scale(false);\n'
                '    p.visible("Lookup");\n'
                '    p.click("field:Slider");\n'
                '    CHECK(ed.button_rect_for_test("Lookup", r));\n'
                '    p.press(other);\n'
                '    // p.click("Unused");\n'
                '  });\n')
            main.write_text(source, encoding="utf-8")
            with patch.object(audit, "TESTS", scratch):
                self.assertNotIn(include.name, list(audit.test_sources()))
                main.write_text(source + '#include "test_controls_1633_buttons.inl"\n'
                                'void run_controls_1633_tests() { run_controls_1633_buttons(); }\n',
                                encoding="utf-8")
                index = audit.test_index()
                actions = audit.editor_interactions(index)
            self.assertEqual(actions[(main.name, "actions")],
                             {("button", "Start"), ("button", "Size"), ("field", "Shared"), ("field", "Slider")})
            self.assertEqual(actions[(include.name, "popup")], {("button", "Reset")})

    def test_unrelated_click_does_not_cover_lookups_or_hovered_rows(self):
        body = '''
          auto r = p.visible("Other");
          p.press(another);
          CHECK(ed.button_rect_for_test("Got it", button));
          button1633_click(ed, unrelated);
          for (const auto *label : {"field:One", "field:Two"}) {
            p.visible(label);
            p.click("Different");
          }
          p.click("Shared");
          p.click("field:Paint");
          p.click("Foldout", "foldout");
          p.change_swatch("field:Color");
          p.pick("field:Mode", "Choice", "Another");
        '''
        self.assertEqual(audit.interaction_labels(body),
                         {("button", "Shared"), ("button", "Different"), ("field", "Paint"),
                          ("field", "Color"), ("field", "Mode")})

    def test_dynamic_control_targets_match_the_clicked_rectangle(self):
        body = '''
          CHECK(ed.button_rect_for_test("Got it", button));
          button1633_click(ed, button);
          for (const auto *label : {"field:One", "field:Two"}) {
            p.click(label);
          }
          click("Delete " + std::string("Layout"));
          for (const auto &c : p.ui().controls)
            if (c.label == "Fix" && c.r.y == y) fix = c.r;
          p.press(fix);
        '''
        self.assertEqual(audit.interaction_labels(body),
                         {("button", "Got it"), ("field", "One"), ("field", "Two"),
                          ("button", "Delete "), ("button", "Fix")})


class FaceAssignmentCoverage(unittest.TestCase):
    def test_clicking_slot_then_hovering_assignment_leaves_assignment_uncovered(self):
        body = """
        auto find = [&](const std::string &name, Recti &r) {
          const auto it = ui.button_rects.find(name);
          if (it == ui.button_rects.end()) return false;
          r = it->second;
          return true;
        };
        CHECK(find("field:Material Slot", slot));
        CHECK(find("Assign to Faces", assign));
        for (auto event : {R34ET::MouseDown, R34ET::MouseUp})
          step({r34_mouse(event, slot.x, slot.y)});
        for (auto event : {R34ET::MouseMove})
          step({r34_mouse(event, assign.x, assign.y)});
        """
        report = StringIO()
        with patch.object(sys, "argv", ["audit", "--check", "--widget-baseline"]), \
                patch.multiple(audit, test_index=lambda: {("test_editor.cpp", "hover"): body},
                               widgets=lambda: [("button", "Assign to Faces")],
                               read_widget_baseline=set, console_commands=list,
                               keymap_actions=lambda: ([], {}), windows=list, reach_rows=list), \
                redirect_stdout(report), redirect_stderr(report):
            status = audit.main()
        self.assertEqual(status, 1, report.getvalue())
        self.assertIn("New uncovered widget: button 'Assign to Faces'", report.getvalue())


if __name__ == "__main__":
    unittest.main()
