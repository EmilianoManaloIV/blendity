# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise gallery generation, replay oracles and damaged-copy handling."""
import argparse
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

from gallery import ROOT, NAMES

SCRIPT = Path(__file__).with_name("gallery.py")


def invoke(mode, originals, destination, success=True):
    result = subprocess.run([sys.executable, "-B", str(SCRIPT), mode, str(originals),
                             str(destination)], text=True, capture_output=True)
    if (result.returncode == 0) != success:
        raise AssertionError(result)
    return result.stdout


def support_hit(parts, origin, point):
    # Pinned cc1 boxes rotate only about Y. Transform the sample into box space.
    u, v = point[0]-origin[0], point[2]-origin[1]
    for x, y, z, w, h, d, _, qy, _, qw in parts:
        c, t = 1-2*qy*qy, 2*qy*qw
        if (abs(point[1]-y-h/2) < .01 and abs(c*(u-x)-t*(v-z)) <= w/2
                and abs(t*(u-x)+c*(v-z)) <= d/2):
            return True
    return False


class Gallery(unittest.TestCase):
    def check_stairs(self, raw, stairs):
        for owner in ("128", "130", "132", "134"):
            block = raw.split(f"\nobject {owner} ".encode())[1]
            transform = block.splitlines()[1].split()
            origin = float(transform[1]), float(transform[3])
            fields = block.split(b'Parts "')[1].split(b'"')[0].split()[6:]
            parts = [list(map(float, fields[j+3:j+13])) for j in range(0, len(fields), 15)]
            paths = [p for p in stairs["supportPaths"] if p["owner"] == owner]
            self.assertEqual(len(paths), 12)
            points = [point for path in paths for point in path["xyz"]]
            if owner == "134":
                points.extend(stairs["rayCenters"])
            for point in points:
                self.assertTrue(support_hit(parts, origin, point), (owner, point))


    def test_recovery(self):
        with tempfile.TemporaryDirectory(dir=ROOT) as tmp:
            first = Path(tmp) / "first"
            digest = invoke("prepare", ORIGINALS, first)
            self.assertEqual(invoke("verify", ORIGINALS, first), digest)
            for name in NAMES:
                self.assertTrue((first / (name+".scene")).read_bytes().startswith(b"blendity_scene "))
            self.check_routes(first)
            for name in ("mixed.scene", "outdoor.json"):
                path = first / name
                raw = path.read_bytes()
                path.write_bytes(raw[:-1])
                invoke("verify", ORIGINALS, first, False)
                invoke("prepare", ORIGINALS, first, False)
                self.assertEqual(path.read_bytes(), raw[:-1])
                path.write_bytes(raw)
            second = Path(tmp) / "second"
            self.assertEqual(invoke("prepare", ORIGINALS, second), digest)
            for path in first.iterdir():
                self.assertEqual(path.read_bytes(), (second / path.name).read_bytes())
            for source in ("Northlight Exchange", "Cross-Dock Freight", "Festival Square"):
                filename = source+".scene"
                (second / filename).write_bytes((ORIGINALS / filename).read_bytes()+b" ")
            invalid = Path(tmp) / "invalid"
            invoke("prepare", second, invalid, False)
            self.assertFalse(invalid.exists())

    def check_routes(self, directory):
        records = {name: json.loads((directory / (name+".json")).read_bytes()) for name in NAMES}
        north = records["northlight"]
        self.check_stairs((directory / "northlight.scene").read_bytes(), north["stairs"])
        self.assertEqual(len(north["expected"]["members"]), 41)
        self.assertEqual(len(north["stairs"]["rayCenters"]), 1400)
        self.assertEqual(len(north["stairs"]["supportPaths"]), 48)
        self.assertEqual([len(s["members"]) for s in records["mixed"]["expected"]["states"]],
                         [5, 5, 2, 4, 4, 5])
        freight = records["freight"]
        control = [step["xyz"] for step in freight["controlRoute"]]
        self.assertEqual([control[i] for i in (1, 4, 7)], [[-6, 1, 4], [6, 1, 4], [0, .375, 11.75]])
        self.assertEqual(freight["expected"]["controlGroupEvents"], [])
        self.assertEqual(records["festival"]["expected"]["unloaded"], ["9", "10", "9004"])
        for name, count in (("freight", 96), ("festival", 256)):
            record = records[name]
            active, events, winners = set(), [], []
            for step in record["route"]:
                inside = set()
                for sensor, member in zip(record["sensors"], record["expected"]["members"]):
                    if all(abs(x-c) <= h for x, c, h in
                           zip(step["xyz"], sensor["center"], sensor["half"])):
                        inside.add(member[0])
                for group in sorted(active ^ inside):
                    events.append([step["tick"], step["actor"], group,
                                   "Enter" if group in inside else "Exit"])
                if name == "festival" and step["tick"] % 4 == 2:
                    winners.append(max(inside))
                active = inside
            self.assertEqual(len(events), count)
            self.assertEqual(events, record["expected"]["events"])
            if name == "festival":
                self.assertEqual(winners, ["300", "301", "302"] * 32)
                self.assertEqual(winners, record["expected"]["winners"])


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("originals", type=Path)
    ORIGINALS = parser.parse_args().originals
    unittest.main(argv=[sys.argv[0]])
