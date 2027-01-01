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

    def nested_test(self, relative, body):
        path = self.witnesses.parent / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(f'  test("fixture interaction", [] {{\n{body}\n  }});\n', encoding="utf-8")
        return path

    def test_registered_sources_share_titles_and_keep_independent_witnesses(self):
        self.write_witnesses("")
        volume = self.nested_test("vg124/test_1026.cpp", 'ed.command("focus");')
        artist = self.nested_test("artist126/components/a126_components_acceptance.cpp",
                                  'ed.button_rect_for_test("Existing Button", rect);')
        self.write_baseline(self.known[1:])
        result = self.audit("--check", "--widget-baseline")
        self.assertIn("| command | `focus` | 1 | fixture interaction", result.stdout)
        self.assertIn("| widget:button | `Existing Button` | 1 | fixture interaction", result.stdout)
        volume.unlink()
        artist.unlink()
        result = self.audit("--check", "--widget-baseline", status=1)
        self.assertIn("| command | `focus` | 0 |", result.stdout)
        self.assertIn("New uncovered widget: button 'Existing Button'", result.stderr)

    def test_volume_support_sources_match_the_build_list(self):
        self.write_witnesses("")
        for group in ("journeys", "baked", "accessibility"):
            self.nested_test(f"vg124/{group}/helper.cpp", 'ed.command("focus");')
        result = self.audit("--check")
        self.assertIn("| command | `focus` | 3 |", result.stdout)

    def test_top_level_cpp_sources_match_the_build_list(self):
        self.write_witnesses("")
        self.nested_test("editor_journey.cpp", 'ed.command("focus");')
        self.nested_test("other/editor_journey.cpp", 'ed.command("focus");')
        result = self.audit("--check")
        self.assertIn("| command | `focus` | 1 |", result.stdout)
        self.assertIn("2 tests read", result.stdout)

    def test_collider_and_live_link_sources_match_the_build_list(self):
        self.write_witnesses("")
        for path in ("ac123/test_batch.cpp", "ll125/test_1063.cpp"):
            self.nested_test(path, 'ed.command("focus");')
        for path in ("ac123/helper.cpp", "ac123/sub/test_batch.cpp", "ll125/test_106.cpp",
                     "ll125/test_106x.cpp", "ll125/test_10630.cpp", "ll125/sub/test_1063.cpp"):
            self.nested_test(path, 'ed.command("focus");')
        result = self.audit("--check")
        self.assertIn("| command | `focus` | 2 |", result.stdout)
        self.assertIn("3 tests read", result.stdout)

    def test_inline_and_callback_registrations_stop_at_their_own_call(self):
        self.witnesses.write_text(
            '  test("focus", callback);\n'
            '  test("focus", [] { CHECK(true); });\n'
            '  test("split "\n       "title", [] { auto json = R"data({"value":")"})data"; });\n'
            '  // test("comment", [] { ed.command("focus"); });\n'
            '  test("focus", [] { CHECK(name == ")"); ed.command("focus"); });\n'
            '    test("focus", [] { ed.command("focus"); });\n'
            '  void unrelated() { ed.command("focus"); }\n', encoding="utf-8")
        result = self.audit("--check")
        self.assertIn("| command | `focus` | 2 |", result.stdout)
        self.assertIn("5 tests read", result.stdout)

    def test_multiline_raw_strings_cannot_register_tests_or_end_a_witness(self):
        self.witnesses.write_text('''  test("data", [] {
    const char *data = R"json(
      });
      test("fake", [] { ed.command("focus"); });
    )json";
  });
  test("real", [] {
    auto data = R"(
      );
    )";
    ed.command("focus");
  });
''', encoding="utf-8")
        result = self.audit("--check")
        self.assertIn("| command | `focus` | 1 | real", result.stdout)
        self.assertIn("2 tests read", result.stdout)

    def test_library_download_needs_registered_enabled_click_and_request(self):
        with self.controls.open("a", encoding="utf-8") as controls:
            controls.write('u.button({0, 0, 20, 20}, "Download...");\n'
                           'u.button({0, 0, 20, 20}, "Download");\n')
        fixture = '''struct LibraryDownloadTests {
  static void check(int width) {
    ed.button_rect_for_test("Download...", download);
    const int x = download.x + download.w / 2, y = download.y + download.h / 2;
    switch_libraries(false);
    r34_click(ed, x, y);
    switch_libraries(true);
    r34_click(ed, x, y);
    CHECK(ed.upd_.manual && ed.upd_.want_libs && !ed.upd_.download);
  }
  static void run() {
    test("Download...", [] { check(640); });
    test("Download...", [] { ed.button_rect_for_test("Download...", r); });
  }
};
void run_editor_tests() {
  bl::LibraryDownloadTests::run();
  test("other", [] { ed.command("focus"); check(1280); });
}
'''
        self.write_baseline(self.known + [["button", "Download"]])
        self.witnesses.write_text(fixture, encoding="utf-8")
        result = self.audit("--check", "--widget-baseline")
        self.assertIn("| widget:button | `Download...` | 1 | Download...", result.stdout)
        self.assertIn("| widget:button | `Download` | 0 |", result.stdout)
        for missing in ("bl::LibraryDownloadTests::run();", "check(640);", "switch_libraries(true);",
                        "CHECK(ed.upd_.manual && ed.upd_.want_libs && !ed.upd_.download);"):
            with self.subTest(missing=missing):
                self.witnesses.write_text(fixture.replace(missing, ""), encoding="utf-8")
                result = self.audit("--check", "--widget-baseline", status=1)
                self.assertIn("New uncovered widget: button 'Download...'", result.stderr)
        for expression in ("!ed.upd_.want_libs", "!(ed.upd_.want_libs)", "ed.upd_.want_libs == false",
                           "ed.upd_.want_libs && ready ? confirmed : idle", "ed.upd_.want_libs || ready", "is_disabled(ed.upd_.want_libs)"):
            with self.subTest(expression=expression):
                self.witnesses.write_text(fixture.replace("ed.upd_.want_libs", expression), encoding="utf-8")
                result = self.audit("--check", "--widget-baseline", status=1)
                self.assertIn("New uncovered widget: button 'Download...'", result.stderr)
                self.assertIn("| widget:button | `Download...` | 0 |", result.stdout)

    def test_unbuilt_sources_and_comments_cannot_cover_required_routes(self):
        self.write_witnesses("")
        for path in ("vg124/test_123.cpp", "vg124/test_123x.cpp", "vg124/test_12345.cpp",
                     "vg124/other/test_1026.cpp", "artist126/a126_root.cpp",
                     "artist126/a/test_example.cpp", "artist126/a/sub/a126_example.cpp",
                     "fixtures/test_example.cpp"):
            self.nested_test(path, 'ed.command("focus");')
        self.nested_test("vg124/test_1000.cpp", '// ed.command("focus");')
        self.nested_test("artist126/a/a126_tests.cpp", '/* ed.command("focus"); */')
        result = self.audit("--check", "--widget-baseline", status=1)
        self.assertIn("| command | `focus` | 0 |", result.stdout)
        self.assertIn("3 tests read", result.stdout)

    def test_workspace_labels_are_tracked_across_layout_changes(self):
        original = self.controls.read_text(encoding="utf-8")
        rows = ('workspace_controls(lay, "materials", {\n'
                '  {"uv", "Edit UVs", "Help text."},\n'
                '  {"preview", dynamic_label, "Preview."},\n'
                '  // {"hidden", "Comment", ""},\n'
                '  {"render", "Open Render", "More help.", true}});\n'
                '// workspace_controls(lay, "old", {{"dead", "Comment", ""}});\n'
                '/* workspace_controls(lay, "old", {{"dead", "Comment", ""}}); */\n'
                'other(lay, "other", {{"other", "Unrelated", ""}});\n')
        self.controls.write_text(original + rows, encoding="utf-8")
        self.write_baseline(self.known + [["button", "Edit UVs"]])
        self.write_witnesses('ed.command("focus");\nCHECK(fixture.rect("Open Render").empty());')
        failed = self.audit("--check", "--widget-baseline", status=1)
        self.assertIn("New uncovered widget: button 'Open Render'", failed.stderr)
        self.write_witnesses('ed.command("focus");\nfixture.context.focus_first_in(fixture.rect("Open Render"));')
        passed = self.audit("--check", "--widget-baseline")
        self.assertIn("5 widgets, 4 not driven by label", passed.stdout)
        self.controls.write_text(original, encoding="utf-8")
        stale = self.audit("--check", "--widget-baseline", status=1)
        self.assertIn("Stale widget baseline entry: button 'Edit UVs'", stale.stderr)

    def test_face_assignment_requires_a_recorded_rectangle_and_click(self):
        with self.controls.open("a", encoding="utf-8") as controls:
            controls.write('Recti assign{x, y, w, h};\nu.button(assign, "Assign to Faces");\n')
        self.write_witnesses('ed.command("focus");\nCHECK(find("Assign to Faces", assign));')
        failed = self.audit("--check", "--widget-baseline", status=1)
        self.assertIn("New uncovered widget: button 'Assign to Faces'", failed.stderr)
        self.write_witnesses('ed.command("focus");\nCHECK(ed.button_rect_for_test("Assign to Faces", assign));')
        failed = self.audit("--check", "--widget-baseline", status=1)
        self.assertIn("New uncovered widget: button 'Assign to Faces'", failed.stderr)
        lookup = ('ed.command("focus");\n'
                  'auto find = [&](const std::string &name, Recti &r) { return ui.button_rects.find(name); };\n'
                  'CHECK(find("Assign to Faces", assign));\n')
        events = 'for (auto event : {R34ET::MouseDown, R34ET::MouseUp})\n'
        self.write_witnesses(lookup + events +
                             '  step({r34_mouse(event, slot.x, slot.y)});\n'
                             'for (auto event : {R34ET::MouseMove})\n'
                             '  step({r34_mouse(event, assign.x, assign.y)});')
        failed = self.audit("--check", "--widget-baseline", status=1)
        self.assertIn("New uncovered widget: button 'Assign to Faces'", failed.stderr)
        self.write_witnesses(lookup + events +
                             '  step({r34_mouse(event, assign.x + assign.w / 2, assign.y + assign.h / 2)});')
        passed = self.audit("--check", "--widget-baseline")
        self.assertIn("| widget:button | `Assign to Faces` | 1 | fixture interaction", passed.stdout)

    def test_renaming_face_assignment_exposes_the_new_label(self):
        with self.controls.open("a", encoding="utf-8") as controls:
            controls.write('Recti assign{x, y, w, h};\nu.button(assign, "Apply to Faces");\n')
        failed = self.audit("--check", "--widget-baseline", status=1)
        self.assertIn("New uncovered widget: button 'Apply to Faces'", failed.stderr)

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
