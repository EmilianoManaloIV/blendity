# SPDX-License-Identifier: GPL-2.0-or-later
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from check_rollback_122 import compare
from image_compare import write_png


class RollbackTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        root = Path(tmp.name)
        self.a, self.b = root / "a", root / "b"
        self.x, self.y = root / "x.png", root / "y.png"
        for folder in (self.a, self.b):
            (folder / "bridges").mkdir(parents=True)
            (folder / "app.exe").write_bytes(b"binary")
            (folder / "bridges" / "version").write_bytes(b"1")
        self.args = self.a, self.b, self.x, self.y
        for png in self.x, self.y:
            write_png(str(png), 2, 1, bytes(6))

    def test_files(self):
        self.assertEqual(compare(*self.args)["status"], "match")
        (self.b / "app.exe").write_bytes(b"edited")
        (self.b / "bridges" / "version").unlink()
        (self.b / "extra").write_bytes(b"")
        report = compare(*self.args)
        self.assertEqual(report["status"], "fail")
        self.assertEqual(report["changed_files"], ["app.exe", "bridges/version", "extra"])

    def test_unreadable_bridges_cannot_match(self):
        read = Path.iterdir

        def blocked(path):
            if path.name == "bridges":
                raise PermissionError(path)
            return read(path)

        with patch.object(Path, "iterdir", blocked), self.assertRaises(PermissionError):
            compare(*self.args)

    def test_independent_inputs(self):
        for args in ((self.a, self.a, self.x, self.y), (self.a, self.b, self.x, self.x)):
            with self.assertRaises(ValueError):
                compare(*args)
        with self.assertRaises(ValueError):
            compare(*self.args, blockout=True)
        write_png(str(self.y), 1, 2, bytes(6))
        with self.assertRaises(ValueError):
            compare(*self.args)

    def test_timing_pixels_still_require_review(self):
        data = bytearray(960 * 540 * 3)
        write_png(str(self.x), 960, 540, data)
        for x, y in ((213, 164), (310, 181), (222, 192), (705, 530)):
            data[(y * 960 + x) * 3] = 1
        write_png(str(self.y), 960, 540, data)
        self.assertEqual(compare(*self.args)["status"], "fail")
        report = compare(*self.args, blockout=True)
        self.assertEqual(report["status"], "review")
        self.assertEqual(report["changed_rgb_pixels"], 4)
        self.assertEqual(len(report["regions"]), 4)
        data[-1] = 1
        write_png(str(self.y), 960, 540, data)
        self.assertEqual(compare(*self.args, blockout=True)["status"], "fail")


if __name__ == "__main__":
    unittest.main()
