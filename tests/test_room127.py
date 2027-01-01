# SPDX-License-Identifier: GPL-2.0-or-later
"""Independent checks for disposable room ownership and prefab bindings."""

from pathlib import Path
import sys
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "tools/verification"))
import room127
sys.path.pop(0)


class RoomAcceptance(unittest.TestCase):
    def test_verification_never_repairs_edited_assets_or_removes_extra_files(self):
        with tempfile.TemporaryDirectory(dir=HERE) as scratch:
            root = Path(scratch) / "room"
            room127.prepare(root)
            extra = root / "notes.txt"
            extra.write_bytes(b"keep")
            room127.verify(root)
            for path in sorted(root.rglob("*")):
                if not path.is_file() or path == extra:
                    continue
                with self.subTest(asset=path.name):
                    original = path.read_bytes()
                    path.write_bytes(original + b"edited")
                    with self.assertRaises(ValueError):
                        room127.verify(root)
                    self.assertEqual(path.read_bytes(), original + b"edited")
                    path.write_bytes(original)
            self.assertEqual(extra.read_bytes(), b"keep")

    def test_unity_nests_the_saved_child_before_saving_the_parent(self):
        with tempfile.TemporaryDirectory(dir=HERE) as scratch:
            root = Path(scratch) / "room"
            data = room127.prepare(root)
            source = (root / data["prefab"]["unity"]).read_text()
            self.assertEqual(data["prefab"]["path"], "Entry/Bell")
            steps = ["Directory.Exists(directory)", "AssetDatabase.CreateFolder",
                     "Save(bell, Child)", "InstantiatePrefab(child, entry.transform)",
                     "Save(entry, Parent)", "InstantiatePrefab(asset)",
                     "GetPrefabAssetPathOfNearestInstanceRoot(nested.gameObject) != Child"]
            offsets = [source.index(step) for step in steps]
            self.assertEqual(offsets, sorted(offsets))


if __name__ == "__main__":
    unittest.main()
