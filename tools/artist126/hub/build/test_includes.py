# SPDX-License-Identifier: GPL-2.0-or-later
"""Check native tests using the same relative paths as the Windows test wrappers."""
from pathlib import Path
import re
import unittest


def unresolved(path, text):
    return [name for name in re.findall(r'(?m)^[ \t]*#[ \t]*include[ \t]*"([^"]+)"', text)
            if not (path.parent / name).is_file()]


class Includes(unittest.TestCase):
    def test_sources(self):
        root = Path(__file__).resolve().parents[4] / "tests" / "artist126"
        files = sorted(p for ext in ("cpp", "h") for p in root.glob("*/a126_*." + ext))
        self.assertTrue(files)
        for path in files:
            with self.subTest(path=path):
                self.assertEqual(unresolved(path, path.read_text(encoding="utf-8-sig")), [])

    def test_missing_header(self):
        self.assertEqual(unresolved(Path(__file__), '#include"editor/missing_126.h"'),
                         ["editor/missing_126.h"])


if __name__ == "__main__":
    unittest.main()
