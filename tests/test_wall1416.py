# SPDX-License-Identifier: GPL-2.0-or-later
"""Disposable CPU controls for saved Unreal walls. No native evidence is produced."""
import json
from pathlib import Path
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/ll125/volumes"))
import journal
from probes.ue_volume import archive_mesh, wall_data
from test_journal import native_wall, sample, REV, write


def records(tick):
    return [s.split() for s in native_wall(tick)]


def field(rows, key):
    return next(r for r in rows if r[0] == key)


class NativeWall(unittest.TestCase):
    def test_archiving_requires_original_package_at_each_reopen(self):
        with tempfile.TemporaryDirectory(dir=ROOT) as tmp:
            content, out = Path(tmp)/"Content", Path(tmp)/"unreal"
            (content/"Hub").mkdir(parents=True)
            out.mkdir()
            for first in (1, 3):
                data = wall_data(records(first))
                source = content/"Hub"/Path(data["meshPath"]).name
                with self.assertRaises(RuntimeError):
                    archive_mesh(data, content, out, first)
                source.write_bytes(source.name.encode())
                archive_mesh(data, content, out, first)
                reopened = wall_data(records(first+1))
                archive_mesh(reopened, content, out, first+1)
                self.assertEqual(data["meshSha256"], reopened["meshSha256"])
                source.write_bytes(b"replacement")
                with self.assertRaises(RuntimeError):
                    archive_mesh(reopened, content, out, first+1)

    def test_each_position_and_refresh_direction(self):
        for tick in range(1, 5):
            rows = records(tick)
            wall_data(rows)
            boxes = [r for r in rows if r[0] == "box"]
            self.assertEqual(len(boxes), 66)
            for part, box in enumerate(boxes, 1):
                with self.subTest(tick=tick, part=part):
                    shift = tick >= 3 and part in (1, 12, 23, 34, 45, 56)
                    y = -500 + 100*((part-1) % 11)
                    self.assertEqual(float(box[4]), y - 25*shift)
                    old = box[4]
                    box[4] = str(y if shift else y-25)
                    with self.assertRaises(RuntimeError):
                        wall_data(rows)
                    box[4] = old

    def test_shape_and_identity(self):
        for index in range(2, 12):
            with self.subTest(field=index):
                rows = records(4)
                last = [r for r in rows if r[0] == "box"][-1]
                last[index] = "BlendityLink:65" if index == 2 else "99"
                with self.assertRaises(RuntimeError):
                    wall_data(rows)
        for key in ("box", "manual", "owner", "saved-root", "saved-local"):
            for extra in (False, True):
                with self.subTest(record=key, extra=extra):
                    rows = records(3)
                    (rows.append if extra else rows.remove)(field(rows, key))
                    with self.assertRaises((ValueError, RuntimeError)):
                        wall_data(rows)

    def test_geometry_registration_and_tags(self):
        for key, index, bad in (
                ("owner", 4, "0"), ("owner", 5, "1"), ("owner", 6, "99"),
                ("saved-root", 1, "0"*32), ("saved-root", 1, "x"*32),
                ("saved-root", 5, "0"), ("saved-root", 6, "67"), ("saved-root", 7, "0"),
                ("saved-local", 2, "0"), ("manual", 1, "Other"), ("manual", 2, "z"*32),
                ("manual", 2, "0"*32), ("manual", 3, "13"), ("manual", 4, "0"),
                ("manual", 5, "99"), ("manual", -1, "99")):
            with self.subTest(record=key, index=index, bad=bad):
                rows = records(2)
                field(rows, key)[index] = bad
                with self.assertRaises((ValueError, RuntimeError)):
                    wall_data(rows)

    def test_metadata_and_actions(self):
        for tick in (1, 3):
            for index, value in enumerate(("other", "2", "wrong", "missing", "0"*32)):
                with self.subTest(tick=tick, stamp=index):
                    rows = records(tick)
                    root = field(rows, "saved-root")
                    stamp = root[-1].split(":")
                    stamp[index] = value
                    root[-1] = ":".join(stamp)
                    with self.assertRaises(RuntimeError):
                        wall_data(rows)
            for message in (None, "Connection failed", "Could not write", "refreshed."):
                with self.subTest(tick=tick, failure=message):
                    rows = records(tick)
                    rows.remove(field(rows, "copy"))
                    if message:
                        rows.append(["copy", message])
                    with self.assertRaises(RuntimeError):
                        wall_data(rows)
        rows = records(4)
        field(rows, "owner")[3] = field(records(2), "owner")[3]
        with self.assertRaises(RuntimeError):
            wall_data(rows)


class JournalWall(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory(dir=ROOT / "tests")
        self.addCleanup(temp.cleanup)
        self.run = Path(temp.name)
        sample(self.run, "unreal", "wall", {})
        self.folder = self.run / "supplement/wall"
        self.path = self.folder / "unreal/wall.jsonl"
        self.verify()

    def verify(self):
        case = journal.Case(journal.Evidence(self.run), "unreal", "wall",
                            dict(revision=REV, binary="b"*64))
        return journal.wall(case)

    def test_consistent_replacement_in_raw_and_summary(self):
        for tick, key, index, value in (
                (2, "owner", 2, "Wall2"), (4, "saved-root", 1, "c"*32),
                (4, "saved-root", 2, "Component2"), (2, "saved-root", 3, "99"),
                (3, "saved-root", 4, "99"), (3, "saved-local", 1, "99"),
                (4, "manual", 2, "d"*32)):
            with self.subTest(tick=tick, key=key, index=index):
                path = self.folder / f"unreal/{tick}.raw"
                saved, original = path.read_bytes(), self.path.read_bytes()
                raw = json.loads(saved)
                rows = records(tick)
                field(rows, key)[index] = value
                raw["native"] = [" ".join(row) for row in rows]
                write(path, raw)
                entries = [json.loads(line) for line in original.splitlines()]
                entries[tick-1]["data"].update(wall_data(rows))
                self.path.write_text("".join(json.dumps(e)+"\n" for e in entries))
                with self.assertRaises(ValueError):
                    self.verify()
                path.write_bytes(saved)
                self.path.write_bytes(original)

    def test_independent_map_and_mesh(self):
        for path in (self.folder/"unreal").glob("*"):
            if path.suffix in (".uasset", ".umap"):
                with self.subTest(package=path.name):
                    saved = path.read_bytes()
                    path.write_bytes(saved+b"changed")
                    with self.assertRaises(ValueError):
                        self.verify()
                    path.write_bytes(saved)

    def test_signed_zero_after_reopen(self):
        path = self.folder / "unreal/4.raw"
        raw = json.loads(path.read_bytes())
        raw["native"] = [s.replace(" 0 ", " -0.000000000 ") if s.startswith(("owner ", "manual "))
                         else s for s in raw["native"]]
        write(path, raw)
        self.verify()

    def test_offline_transport_contradictions(self):
        path = self.folder / "unreal/4.raw"
        original = json.loads(path.read_bytes())
        lines = original["native"]
        for change in (dict(session={"messages": 456}), dict(state=["transport 2 123 456"]),
                       dict(native=["step 4 offline 0 456", *lines[1:]]),
                       dict(native=lines + ["transport 2 123 456"])):
            with self.subTest(field=list(change)):
                write(path, dict(original, **change))
                with self.assertRaises(ValueError):
                    self.verify()

    def test_raw_replay(self):
        for key, value in (("pid", 1), ("tick", 3), ("plan", {}), ("native", []),
                           ("mapSha256", "a"*64), ("meshSha256", "b"*64),
                           ("native", [s.replace("Wall ", "Other ") for s in native_wall(4)])):
            with self.subTest(field=key):
                path = self.folder / "unreal/4.raw"
                saved = path.read_bytes()
                raw = json.loads(saved)
                raw[key] = value
                write(path, raw)
                with self.assertRaises(ValueError):
                    self.verify()
                path.write_bytes(saved)
        path.unlink()
        with self.assertRaises(ValueError):
            self.verify()


if __name__ == "__main__":
    unittest.main()
