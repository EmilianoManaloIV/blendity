# SPDX-License-Identifier: GPL-2.0-or-later
import contextlib
import hashlib
import io
import json
from pathlib import Path
import tempfile
import unittest

from tools.artist126.hub.textures1418 import check


VERSION = "Godot Engine v4.7.2.stable.official.ed1daf0bf - https://godotengine.org"
DEVICE = "OpenGL API 3.3.0 NVIDIA 610.88 - Compatibility - Using Device: NVIDIA - GeForce RTX 4070 SUPER"
BANNER = f"{VERSION}\n{DEVICE}\n\n"
ORIGIN = "   at: ~Utilities (drivers/gles3/storage/utilities.cpp:82)\n"


def leak(gl_id, size=349524):
    return f"ERROR: Texture with GL ID of {gl_id}: leaked {size} bytes.\n" + ORIGIN


class ShutdownLogTest(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name)

    def log(self, name, content=BANNER):
        path = self.root / name
        path.write_text(content, encoding="utf-8")
        return path

    def scan(self, layout):
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            code = check.main([layout, str(self.root)])
        return code, {row["phase"]: row for row in map(json.loads, output.getvalue().splitlines())}

    def test_recognizes_recurring_pair_across_ids_and_order(self):
        for ids in ((475, 476), (1182, 1181)):
            with self.subTest(ids=ids):
                row = check.inspect(self.log("output.log", BANNER + "".join(map(leak, ids))))
                self.assertEqual(row["status"], "leak")
                self.assertEqual(row["allocations"], dict.fromkeys(ids, 349524))
                self.assertEqual(row["reported_bytes"], 699048)
                self.assertTrue(row["adjacent_pair_349524"])

    def test_other_reported_allocations_are_still_leaks(self):
        for tail, total in (
            (leak(12), 349524),
            (leak(12) + leak(13, 1048576), 1398100),
            (leak(12) + leak(13) + leak(14), 1048572),
        ):
            with self.subTest(tail=tail):
                row = check.inspect(self.log("output.log", BANNER + tail))
                self.assertEqual(row["status"], "leak")
                self.assertEqual(row["reported_bytes"], total)
                self.assertFalse(row["adjacent_pair_349524"])

    def test_four_editor_log_phases_preserve_shutdown_evidence(self):
        live = self.log("godot-live.log")
        self.log("godot-offline.log")
        self.log("godot-clean.log", BANNER + leak(475) + leak(476))
        self.log("observations.json", '{"verified": true}')

        code, rows = self.scan("four")

        self.assertEqual(code, 1)
        self.assertEqual({phase: row["status"] for phase, row in rows.items()},
                         {"live": "quiet", "offline": "quiet", "clean": "leak"})
        self.assertEqual(rows["clean"]["allocations"], {"475": 349524, "476": 349524})
        self.assertEqual(rows["live"]["sha256"], hashlib.sha256(live.read_bytes()).hexdigest())
        self.assertNotIn("process_exit", rows["live"])
        self.assertNotIn("owner", rows["live"])

    def test_missing_unreadable_or_wrong_environment_requires_review(self):
        live = self.log("godot.log")
        path = self.root / "offline.log"
        for name, evidence in (
            ("missing", None),
            ("wrong engine", BANNER.replace("4.7.2", "4.7.1").encode()),
            ("wrong renderer", BANNER.replace("OpenGL API", "Vulkan API").encode()),
            ("wrong URL", BANNER.replace("godotengine.org", "godotengineXorg").encode()),
            ("invalid API", BANNER.replace("3.3.0 NVIDIA 610.88", "?").encode()),
            ("missing device", BANNER.replace("NVIDIA - GeForce RTX 4070 SUPER", "?").encode()),
            ("invalid encoding", b"\xff"),
            ("empty", b""),
        ):
            with self.subTest(name=name):
                if evidence is not None:
                    path.write_bytes(evidence)
                code, rows = self.scan("single")
                self.assertEqual(code, 2)
                self.assertEqual(rows["live"]["path"], str(live))
                self.assertEqual(rows["live"]["status"], "quiet")
                self.assertEqual(rows["offline"]["status"], "review")
                self.assertTrue(rows["offline"]["error"])

    def test_malformed_or_orphaned_diagnostics_never_appear_quiet(self):
        self.log("offline.log")
        for tail in (
            ORIGIN,
            leak(12).splitlines()[0] + "\n",
            leak(12).replace("349524", "?"),
            leak(12).replace("utilities.cpp:82", "utilities.cpp:83"),
            leak(12) + leak(12),
            leak(0),
            leak(12, 0),
        ):
            with self.subTest(tail=tail):
                self.log("godot.log", BANNER + tail)
                code, rows = self.scan("single")
                self.assertEqual(code, 2)
                self.assertEqual(rows["live"]["status"], "review")

    def test_review_retains_recognized_allocations(self):
        self.log("offline.log")
        self.log("godot.log", BANNER + leak(475) + leak(476) + "room data checks passed\n")

        code, rows = self.scan("single")

        self.assertEqual(code, 2)
        self.assertEqual(rows["live"]["status"], "review")
        self.assertEqual(rows["live"]["reported_bytes"], 699048)
        self.assertTrue(rows["live"]["adjacent_pair_349524"])
