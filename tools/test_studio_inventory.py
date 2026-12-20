# SPDX-License-Identifier: GPL-2.0-or-later
"""Independent checks of the 0846 static baseline. Run with python tools/test_studio_inventory.py."""
import re
import unittest

import studio_inventory as audit


class Inventory(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.rows = audit.inventory()

    def names(self, kind):
        return {k.split(":", 1)[1] for k in self.rows if k.startswith(kind + ":")}

    def source(self, name):
        return (audit.ROOT / "src/editor" / name).read_text(encoding="utf8")

    def test_seven_nonempty_columns_and_unique_keys(self):
        lines = audit.render(self.rows).splitlines()
        self.assertEqual(lines[0], "id\tlabel\towner\troutes\tstate\ttests\tmissing")
        self.assertEqual(len(lines), len(self.rows) + 1)
        for line in lines[1:]:
            fields = line.split("\t")
            self.assertEqual(len(fields), 7, fields[0])
            self.assertTrue(all(fields), fields[0])
            self.assertRegex(fields[2], r"^src/editor/\w+\.cpp:\d+")
            self.assertRegex(fields[5], r"^tests/test_\w+\.cpp:\d+|^external browser")

    def test_registered_windows(self):
        ordered = re.findall(r"\{WindowKind::(\w+),", self.source("modules.cpp"))
        self.assertEqual(len(ordered), 28)
        self.assertEqual(ordered[7], "Research")
        self.assertEqual(set(ordered), self.names("window"))
        self.assertIn("retired", self.rows["window:Research"][3])
        self.assertEqual(set(ordered) - {"Research"}, self.names("detached"))
        copies = {n for n in self.names("detached") if "Duplicate" in self.rows["detached:" + n][3]}
        self.assertEqual(copies, {"Game", "Scene", "Inspector"})

    def test_registration_and_dispatch(self):
        source = self.source("editor_commands.cpp")
        listed = set(re.findall(r'"([^"]+)"', source.split("kConsoleCommands[]")[1].split("};")[0]))
        self.assertEqual(len(listed), 235)
        self.assertEqual(self.names("command"), listed | {"blender", "collaboration"})
        for extra in ("blender", "collaboration"):
            self.assertIn("absent", self.rows["command:" + extra][3])
        self.assertEqual(len(self.names("palette")), self.source("command_palette.cpp").split("std::string lower")[0].count('{"'))
        self.assertIn("palette:uv unwrap", self.rows)
        registrations = self.source("keymap.cpp").split("ShortcutAction> acts =")[1].split("return acts")[0]
        self.assertEqual(set(re.findall(r'\{"([^"]+)"', registrations)), self.names("action"))
        self.assertIn("Ctrl+8", self.rows["action:window.research"][3])
        self.assertIn("no literal binding", self.rows["action:window.history"][3])

    def test_dialogs_and_hub(self):
        cases = set(re.findall(r"case Dialog::(\w+):", self.source("editor.cpp")))
        self.assertEqual(cases | {"SaveLayout", "DeleteLayout", "ExportBoard"}, self.names("dialog"))
        self.assertNotIn("texture_window", self.rows["dialog:Export"][3])
        self.assertIn("texture_window", self.rows["dialog:ExportTextures"][3])
        self.assertIn("dialog:ConfirmExport", self.rows)
        self.assertIn("tests/test_editor.cpp", self.rows["dialog:ConfirmExport"][5])
        self.assertIn("motion_browser/open_path/Review_Local_Pack", self.names("picker"))
        self.assertEqual(len(self.names("picker")), 23)
        self.assertIn("Choose a Source Model, Map or VPK", audit.render(self.rows))
        self.assertEqual(self.names("hub"), set("Previous Next OpenBookmark Pin Forget New Open Save Setup Clone "
                                                "Recovery Older Close History Updates".split()))


if __name__ == "__main__":
    unittest.main()
