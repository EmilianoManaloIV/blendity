# SPDX-License-Identifier: GPL-2.0-or-later
"""Guard checks only. Never start a process or produce capture evidence."""
from pathlib import Path
import unittest

from driver import inspect, commands


class Guards(unittest.TestCase):
    def test_reject_invalid_receiver_observations(self):
        bound = dict(session="fresh")
        for row in (dict(session="old", x=3, victim=True),
                    dict(session="fresh", x=2, victim=True),
                    dict(session="fresh", x=3, victim=False),
                    dict(session="fresh", x=True, victim=True)):
            with self.subTest(row=row), self.assertRaises(ValueError):
                inspect(row, 4, bound)
        with self.assertRaises(ValueError):
            inspect(dict(session="fresh", x=3, victim=True), 5, bound)

    def test_headless_arguments_are_scoped(self):
        tools = dict.fromkeys(("blender", "godot", "unreal", "unity"), "unused")
        plan = commands(Path("scratch"), Path("capture"), tools)
        self.assertEqual(set(plan), set(tools) | {"sender"})
        self.assertIn("--disable-autoexec", plan["blender"])
        self.assertIn("-nullrhi", plan["unreal"])
        self.assertIn("-nographics", plan["unity"])
        self.assertIn("--headless", plan["godot"])


if __name__ == "__main__":
    unittest.main()
