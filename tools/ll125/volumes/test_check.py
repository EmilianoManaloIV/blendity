# SPDX-License-Identifier: GPL-2.0-or-later
"""CPU regression only. All temporary receiver observations are synthetic."""
import argparse
import json
from pathlib import Path
import tempfile
import unittest

import check
from test_live import crossings

REV = "a" * 40


def write(path, row):
    path.write_text(json.dumps(row), encoding="utf8")


def populate(run, sources):
    refs = check.baseline.references(sources, check.FIXTURES)
    mansion = check.read(check.FIXTURES / "mansion.json")
    digest = check.read(check.FIXTURES / "manifest.json")["files"]["mansion.json"]
    members = [["100", "10", "1"], ["100", "10", "3"], ["100", "11", "4"], ["101", "10", "2"]]
    shared = members[:3] + [["101", "10", "1"], members[3]]
    shapes = [[o, p, True] for o, p in zip(["10", "10", "10", "11"], "1234")]
    states = [dict(tick=i, groups=["100", "101"], members=m,
                   parts=shapes[:-1] if i == 4 else shapes)
              for i, m in enumerate([shared, shared, shared[3:], members,
                                     shared[:2] + shared[3:], shared])]
    for engine in check.baseline.ENGINES:
        physics = engine != "blender"
        header = dict(engine=engine, revision=REV, binary="b"*64, session="synthetic",
                      mode="live", source="receiver", bridge="1.2.5")
        for case, name in check.baseline.SCENES.items():
            row = dict(header, case=case, groups=[], **refs[name])
            row["edited"] = crossings(case, row)
            if not physics:
                for field in ("events", "doorClear", "wallBlocked", "winners"):
                    row["edited"].pop(field, None)
            if physics and case == "northlight":
                row.update(support=[True]*48, rays=[True]*1400)
            write(run / f"{engine}.{case}.json", row)
        common = dict(header, sha256=digest, syncEvents=[], actions=[])
        row = dict(common, case="mansion", groups=["100", "101"], members=members,
                   parts=[], meshes=[])
        if physics:
            row.update(mansion["expected"])
        write(run / f"{engine}.mansion.json", row)
        write(run / f"{engine}.mixed.json", dict(common, case="mixed", states=states,
                                                 start=0, end=6))
        walks = [dict(stair=i, direction=d, method="controller", reached=True, ticks=120)
                 for i in range(1, 5) for d in ("up", "down")] if physics else []
        write(run / f"{engine}.volumes.json", dict(header, walks=walks,
              reconnectedSession="second", **check.observations(physics)))


class Gate(unittest.TestCase):
    def test_capture(self):
        with tempfile.TemporaryDirectory(dir=Path(__file__).parent) as tmp:
            run = Path(tmp)

            def report():
                return check.validate(run, SOURCES, REV)

            self.assertEqual(len(report()["errors"]), 24)
            populate(run, SOURCES)
            result = report()
            self.assertTrue(result["complete"], result["errors"])
            self.assertEqual(len(result["controllerWalks"]["unity"]), 8)
            self.assertEqual(result["controllerWalks"]["blender"], [])
            for key, mutate in [
                ("blender.northlight", lambda r: r.update(rays=[True]*1400)),
                ("unreal.volumes", lambda r: r.update(reconnectedSession="stale")),
                ("unity.volumes", lambda r: r["parts"].pop(64)),
                ("godot.volumes", lambda r: r["disabledReconnect"]["events"].append("Enter")),
                ("unity.volumes", lambda r: r["water"]["fog"].__setitem__(2, False)),
                ("unreal.volumes", lambda r: r["sensorRefs"].__setitem__(2, 0)),
                ("unity.volumes", lambda r: r["walks"].pop()),
                ("unity.volumes", lambda r: r.update(reconnectedSession="synthetic")),
                ("blender.volumes", lambda r: r.update(walks=[{}])),
                ("blender.volumes", lambda r: r.update(support=[True]*48)),
                ("blender.volumes", lambda r: r["camera"].pop()),
                ("unity.mansion", lambda r: r["members"].pop()),
                ("unity.mixed", lambda r: r["states"][1]["parts"].pop()),
                ("godot.freight", lambda r: r.update(mode="replay")),
                ("unreal.festival", lambda r: r.update(revision="c"*40)),
                ("unity.northlight", lambda r: r["support"].pop()),
                ("godot.northlight", lambda r: r["rays"].__setitem__(1399, 1)),
            ]:
                with self.subTest(key=key, change=mutate.__code__.co_firstlineno):
                    path = run / (key + ".json")
                    original = path.read_bytes()
                    row = check.read(path)
                    mutate(row)
                    write(path, row)
                    self.assertIn(key, report()["errors"])
                    path.write_bytes(original)
            self.assertTrue(report()["complete"])


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--sources", type=Path, required=True)
    SOURCES = parser.parse_args().sources
    unittest.main(argv=[__file__])
