# SPDX-License-Identifier: GPL-2.0-or-later
"""Synthetic observations exercise the gate. Never use these as editor evidence."""
import argparse
import hashlib
import json
import tempfile
from pathlib import Path

import verify
from blender_probe import snapshot
from inventory import references


def crossings(case, ref):
    result = dict(syncEvents=[], actions=[], events=[], groups=["300"],
                  members=[["300", "9001", "1"], ["300", "9002", "1"]])
    if case == "northlight":
        result.update(doorClear=True, wallBlocked=True,
                      members=[["300", a, b] for a, b, t in ref["parts"] if t])
    if case == "festival":
        result.update(groups=["300", "301", "302"], labels=["Floor", "Floor", "Stage"],
                      priorities=[0, 0, 10], winners=["300", "301", "302"]*32)
        result["members"].extend([["301", "9003", "1"], ["302", "9004", "1"]])
    for i in range(dict(northlight=1, festival=96, freight=48)[case]):
        ids = ["300"]
        if case == "festival" and i % 3 == 1:
            ids = ["301"]
        if case == "festival" and i % 3 == 2:
            ids.append("302")
        result["events"].extend([[4*i+1, str(i+400), g, "Enter"] for g in ids])
        result["events"].extend([[4*i+3, str(i+400), g, "Exit"] for g in ids])
    return result


def check(sources, fixtures, scratch, blender):
    refs = references(sources, fixtures)
    assert sum(len(r["parts"]) for r in refs.values()) == 1265
    assert sum(len(r["meshes"]) for r in refs.values()) == 24
    assert sum(t for r in refs.values() for _, _, t in r["parts"]) == 41
    assert sum(len({p[0] for p in r["parts"]}) for r in refs.values()) == 112
    path = fixtures / "mansion.json"
    mansion = verify.read(path)
    digest = hashlib.sha256(path.read_bytes()).hexdigest()
    members = [["100", "10", "1"], ["100", "10", "3"], ["100", "11", "4"], ["101", "10", "2"]]
    if blender:
        assert verify.read(blender) == dict(members=members, groups=["100", "101"], parts=[], meshes=[])
        print("Blender mansion metadata matched")
    assert snapshot([{"blendity_id": 5, "blendity_collider": '{"shape":"mesh"}'}])["meshes"] == ["5"]
    shared = members[:3] + [["101", "10", "1"], members[3]]
    shapes = [[o, p, True] for o, p in zip(["10", "10", "10", "11"], "1234")]
    states = [dict(tick=i, groups=["100", "101"], members=m, parts=shapes[:-1] if i == 4 else shapes)
              for i, m in enumerate([shared, shared, shared[3:], members,
                                     shared[:2] + shared[3:], shared])]
    with tempfile.TemporaryDirectory(dir=scratch) as directory:
        run = Path(directory)
        def report():
            return verify.verify(run, sources, fixtures, "a" * 40)

        assert all(r["status"] == "unavailable" for r in report()["results"].values())
        for engine in verify.ENGINES:
            for case in verify.CASES:
                row = dict(engine=engine, case=case, revision="a"*40, binary="b"*64,
                           session="synthetic", mode="live", source="receiver", bridge="1.2.4")
                if case in verify.SCENES:
                    row.update(refs[verify.SCENES[case]], groups=[])
                    row["edited"] = crossings(case, row)
                    if case == "northlight" and engine != "blender":
                        row.update(support=[True]*48, rays=[True]*1400)
                else:
                    row.update(sha256=digest, syncEvents=[], actions=[])
                    if case == "mixed":
                        row.update(start=0, end=6, states=states)
                    else:
                        row.update(members=members, parts=[], meshes=[], groups=["100", "101"])
                        if engine != "blender":
                            row.update(mansion["expected"], actions=[])
                            row["weights"][0][2][0] = 0.01
                (run / f"{engine}.{case}.json").write_text(json.dumps(row), encoding="utf8")
        assert report()["complete"]
        for name, change in [
            ("blender.mansion", lambda d: d["groups"].append("999")),
            ("unity.mixed", lambda d: d["actions"].append("bad")),
            ("godot.mixed", lambda d: d["states"][2]["groups"].pop()),
            ("unity.freight", lambda d: d["edited"]["events"].pop()),
            ("godot.festival", lambda d: d["edited"]["winners"].reverse()),
            ("blender.northlight", lambda d: d.pop("edited")),
            ("blender.mansion", lambda d: d["parts"].append(["10", "1", True])),
            ("unity.northlight", lambda d: d["parts"].__setitem__(0, d["parts"][1])),
            ("godot.northlight", lambda d: d["rays"].pop()),
            ("blender.festival", lambda d: d["meshes"].pop()),
            ("unreal.freight", lambda d: d.update(revision="c"*40)),
            ("godot.mansion", lambda d: d["events"].reverse()),
            ("unity.mansion", lambda d: d["weights"][0][2].__setitem__(0, .011)),
            ("blender.mixed", lambda d: d.update(session="different")),
            ("unreal.mixed", lambda d: d["states"][2]["parts"].pop()),
            ("unity.mixed", lambda d: d.update(mode="replay")),
            ("godot.mixed", lambda d: d.update(binary="d"*64)),
        ]:
            capture = run / (name + ".json")
            original = capture.read_bytes()
            data = json.loads(original)
            change(data)
            capture.write_text(json.dumps(data), encoding="utf8")
            assert not report()["complete"], name
            capture.write_bytes(original)
        capture.write_text('{"mode":"live","mode":"replay"}', encoding="utf8")
        assert report()["results"][name]["status"] == "failed"
    print("Reference inventories and synthetic gate checks passed")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Assertions required")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sources", required=True, type=Path)
    parser.add_argument("--fixtures", default=Path("tests/fixtures/vg124"), type=Path)
    parser.add_argument("--scratch", required=True, type=Path)
    parser.add_argument("--blender", type=Path)
    check(**vars(parser.parse_args()))
