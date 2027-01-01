# SPDX-License-Identifier: GPL-2.0-or-later
"""Run from the joined checkout. Intercept both launches before any native process starts."""
from pathlib import Path
import re
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path.cwd()
sys.path.insert(0, str(ROOT / "tools/verification"))
import artist_flow127
import connected_room127


class JoinedLaunchers(unittest.TestCase):
    def check_group(self, run, symbol):
        argv = run.call_args.args[0]
        requested = argv[argv.index("--group") + 1].split(",")
        runner = (ROOT / "tests/test_main.cpp").read_text(encoding="utf-8")
        table = runner.split("static const TestGroup kTestGroups[] = {")[1].split("\n};")[0]
        entries = re.split(r'\{\s*"([^"]+)"\s*,', table)[1:]
        groups = [name for name, body in zip(entries[::2], entries[1::2]) if symbol in body]
        self.assertTrue(set(groups).intersection(requested), (symbol, groups, requested))

    def test_connected_room_launcher_selects_fixture_exporter(self):
        with tempfile.TemporaryDirectory() as folder, \
                patch.object(connected_room127.pairbase, "_remaining", return_value=90), \
                patch.object(connected_room127, "prepare", return_value=({}, {})), \
                patch.object(connected_room127.subprocess, "run", side_effect=InterruptedError) as run:
            with self.assertRaises(InterruptedError):
                connected_room127.run(Path(folder), "tests", "sender", "unity", 100)
            self.check_group(run, "tests_connected_room127")

    def test_artist_launcher_selects_recovery_and_commit_cases(self):
        with patch.object(sys, "argv", ["flow", __file__]), \
                patch.object(artist_flow127.subprocess, "run", side_effect=InterruptedError) as run:
            with self.assertRaises(InterruptedError):
                artist_flow127.main()
            self.check_group(run, "run_artist_flow127_tests")


if __name__ == "__main__":
    unittest.main()
