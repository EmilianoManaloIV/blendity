# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline identity checks for Unity capture scripts in both bridge distributions."""
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import unity_meta

PACKAGE = ROOT / "bridges/unity/com.blendity.livelink"
# Pin identities independently of the generator. Archive comparisons alone also
# pass if a script and its companion both disappear from the source tree.
SCRIPTS = {
    "Editor/FrozenDisplay.cs": "babec9639a05ea8e4599dc5177c86f92",
    "Editor/MansionCapture.cs": "4156bbd7a61bd4c6fdcb414b86779e03",
    "Editor/MansionTransaction.cs": "a2b87fe68fbbbd4b65534639e3d75a0e",
}


class CaptureScripts(unittest.TestCase):
    def test_capture_scripts_keep_their_unity_identities(self):
        for rel, guid in SCRIPTS.items():
            with self.subTest(script=rel):
                self.assertTrue((PACKAGE / rel).is_file())
                meta = (PACKAGE / (rel + ".meta")).read_bytes().decode("utf-8").replace("\r\n", "\n")
                self.assertTrue(meta.startswith(f"fileFormatVersion: 2\nguid: {guid}\nMonoImporter:\n"), meta)
                self.assertEqual(meta, unity_meta.meta_text(rel, False))


if __name__ == "__main__":
    unittest.main()
