#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise the coverage map CLI against a disposable editor inventory."""
import json
from pathlib import Path
from shutil import copyfile
import subprocess
import sys
from tempfile import TemporaryDirectory
import unittest


class CoverageMapTest(unittest.TestCase):
    def setUp(self):
        scratch = TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        root = Path(scratch.name)
        tools = root / "tools"
        editor = root / "src" / "editor"
        tests = root / "tests"
        for directory in (tools, editor, tests):
            directory.mkdir(parents=True)
        self.script = tools / "test_coverage_map.py"
        copyfile(Path(__file__).with_name(self.script.name), self.script)
        self.baseline = tools / "widget_coverage_baseline.json"
        self.controls = editor / "controls.cpp"
        self.witnesses = tests / "test_editor.cpp"
        (editor / "editor_commands.cpp").write_text(
            'void Editor::run_console_command() { if (c == "focus") {} }\n', encoding="utf-8")
        (editor / "keymap.cpp").write_text('bool Editor::run_action() {}\n', encoding="utf-8")
        (editor / "editor.h").write_text('enum class WindowKind { Count };\n', encoding="utf-8")
        (editor / "modules.cpp").touch()
        self.controls.write_text(
            'u.button({0, 0, 20, 20}, "Shared Label");\n'
            'br.field("Shared Label", value);\n'
            'u.button({0, 0, 20, 20}, "Existing Button");\n', encoding="utf-8")
        self.known = [["button", "Existing Button"], ["button", "Shared Label"], ["field", "Shared Label"]]
        self.write_baseline(self.known)
        self.write_witnesses('ed.command("focus");')

    def write_baseline(self, keys):
        self.baseline.write_text(json.dumps(keys), encoding="utf-8")

    def write_witnesses(self, body):
        self.witnesses.write_text(f'  test("fixture interaction", [] {{\n{body}\n  }});\n', encoding="utf-8")

    def audit(self, *args, status=0):
        result = subprocess.run([sys.executable, str(self.script), *args], capture_output=True,
                                text=True, encoding="utf-8", errors="replace")
        self.assertEqual(result.returncode, status, result.stderr or result.stdout)
        return result

    def test_ordinary_baseline_and_strict_gap_policies(self):
        ordinary = self.audit("--check")
        self.assertIn("1 entries, 0 empty; 3 widgets, 3 not driven by label", ordinary.stdout)
        self.assertIn("| widget:button | `Shared Label` | 0 |", ordinary.stdout)
        self.assertIn("| widget:field | `Shared Label` | 0 |", ordinary.stdout)
        self.audit("--check", "--widget-baseline")
        self.audit("--check", "--widgets", status=1)

    def test_matching_widget_baseline_keeps_required_route_gate(self):
        self.write_witnesses("")
        for args in ((), ("--widget-baseline",)):
            with self.subTest(args=args):
                result = self.audit("--check", *args, status=1)
                self.assertIn("| command | `focus` | 0 |", result.stdout)
                self.assertEqual(result.stderr, "")

    def test_same_count_replacement_names_new_and_stale_keys(self):
        controls = self.controls.read_text(encoding="utf-8")
        self.controls.write_text(controls.replace('br.field("Shared Label"', 'br.field("New Field"'),
                                 encoding="utf-8")
        result = self.audit("--check", "--widget-baseline", status=1)
        self.assertIn("3 widgets, 3 not driven by label", result.stdout)
        self.assertIn("New uncovered widget: field 'New Field'", result.stderr)
        self.assertIn("Stale widget baseline entry: field 'Shared Label'", result.stderr)
        self.assertNotIn("button 'Shared Label'", result.stderr)

    def test_covered_widgets_pass_after_removing_the_stale_entry(self):
        with self.controls.open("a", encoding="utf-8") as controls:
            controls.write('br.field("Covered Addition", value);\n')
        self.write_witnesses('ed.command("focus");\nclick_until(ed, "Existing Button");\n'
                             'ed.button_rect_for_test("field:Covered Addition", rect);')
        result = self.audit("--check", "--widget-baseline", status=1)
        self.assertIn("Stale widget baseline entry: button 'Existing Button'", result.stderr)
        self.assertNotIn("New uncovered widget", result.stderr)
        self.write_baseline(self.known[1:])
        result = self.audit("--check", "--widget-baseline")
        self.assertIn("4 widgets, 2 not driven by label", result.stdout)

    def test_missing_baseline_names_the_expected_file(self):
        self.baseline.unlink()
        result = self.audit("--check", "--widget-baseline", status=1)
        self.assertIn("Invalid widget coverage baseline", result.stderr)
        self.assertIn(self.baseline.name, result.stderr)

    def test_duplicate_or_malformed_baseline_has_an_actionable_error(self):
        cases = (
            (json.dumps(self.known + [self.known[0]]), "duplicate widget key at entry 4: button 'Existing Button'"),
            ('[["button",', "Expecting value"),
            ('{"button": "Existing Button"}', "expected an array"),
            ('[["unrecognized", "Existing Button"]]', "entry 1 must be [kind, label]"),
        )
        for data, diagnostic in cases:
            with self.subTest(data=data):
                self.baseline.write_text(data, encoding="utf-8")
                result = self.audit("--check", "--widget-baseline", status=1)
                self.assertIn("Invalid widget coverage baseline", result.stderr)
                self.assertIn(diagnostic, result.stderr)


if __name__ == "__main__":
    unittest.main()
