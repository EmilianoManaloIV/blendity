"""Synthetic CPU checks only. No editor or network activity."""

import json
from pathlib import Path
import tempfile
import unittest

import verify as v


def write(path, data):
    path.write_text(json.dumps(data), encoding="utf-8")


REV = "a" * 40


def export(path, data):
    log = path.with_suffix(".log")
    dropped = data["app"] == "unity"
    write(log, dict(data, disconnects=[30] if dropped else [],
                    reconnects=[51] if dropped else []))
    write(path, dict(data, raw=v.digest(log)))


def fixture(root, scene):
    folder = root / scene
    folder.mkdir()
    inputs = {}
    for ext in ("scene", "json"):
        path = root / f"{scene}.{ext}"
        write(path, {"id": scene})
        inputs[ext] = v.digest(path)
    common = dict(mode="live", scene=scene, binding="b-" + scene, sender="one",
                  revision=REV, hardware="test", version="1", command="synthetic")
    times = dict(zip("initial changed down isolated up rejoined deleted end".split(),
                     range(10, 90, 10)))
    baseline = dict(owner="victim", asset="wall", mesh="triangles", uv2="uv",
                    transform="0", material="red", light="5", camera="35", group="on")
    changed = dict(baseline, transform="1", material="blue", light="4", camera="50", group="off")
    isolated = dict(changed, transform="2")
    states = dict(initial=baseline, changed=changed, isolated=isolated)
    write(folder / "source.json", dict(common, binary="f"*64, ms=times, inputs=inputs,
                                       drop="unity", states=states))
    states.update(rejoined=isolated, deleted=dict(isolated, owner=None))
    for i, app in enumerate(v.APPS):
        events = []
        for stage, state in states.items():
            if app == "unity" and stage == "isolated":
                continue
            fresh = app == "unity" and stage in ("rejoined", "deleted")
            events.append(dict(stage=stage, state=state, session=app + str(int(fresh)),
                               seq=len(events)+1-2*int(fresh), ms=times[stage]+1, local="a"*64))
        export(folder / f"{app}.json", dict(common, origin="receiver", app=app,
              project=app, peer=app, profile="test", bridgeVersion="1.2.5",
              binary=str(i)*64, events=events))


class Live(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        fixture(self.root, "mansion")

    def passes(self):
        rows = v.verify(self.root, self.root, REV)["cells"]
        self.assertEqual(len(rows), 40)
        return sum(row["status"] == "pass" for row in rows)

    def test_recovery_and_complete_matrix(self):
        self.assertEqual(self.passes(), 4)
        for scene in v.SCENES:
            if scene != "mansion":
                fixture(self.root, scene)
        self.assertEqual(self.passes(), 40)

    def test_block_whole_scene(self):
        for app, index, key, value in [
                ("unity", 2, "session", "unity0"), ("unity", 2, "state", {}),
                ("godot", 2, "ms", 50), ("godot", 2, "seq", 2),
                ("blender", 4, "local", "b"*64), ("unreal", 1, "session", "new"),
                ("unity", None, "peer", "godot"), ("unity", None, "mode", "replay"),
                ("unity", None, "sender", "two"), ("unity", None, "revision", "b"*40),
                ("unity", None, "bridgeVersion", "1.2.4"),
                ("godot", None, "origin", "sender"), ("godot", None, "events", [])]:
            with self.subTest(app=app, index=index, key=key):
                path = self.root / "mansion" / f"{app}.json"
                original = v.read(path)
                data = v.read(path)
                target = data if index is None else data["events"][index]
                target[key] = value
                export(path, data)
                self.assertEqual(self.passes(), 0)
                export(path, original)

    def test_early_or_extra_reconnect(self):
        for app, times in [("unity", [39]), ("unity", [62]), ("godot", [51])]:
            path = self.root / "mansion" / f"{app}.json"
            log = path.with_suffix(".log")
            original = v.read(path)
            write(log, dict(v.read(log), reconnects=times))
            write(path, dict(original, raw=v.digest(log)))
            self.assertEqual(self.passes(), 0)
            export(path, original)
            self.assertEqual(self.passes(), 4)

    def test_unrelated_log(self):
        path = self.root / "mansion/unity.json"
        log = path.with_suffix(".log")
        write(log, dict(v.read(log), scene="vr"))
        write(path, dict(v.read(path), raw=v.digest(log)))
        self.assertEqual(self.passes(), 0)

    def test_delete_and_inputs(self):
        path = self.root / "mansion/unity.json"
        original = v.read(path)
        data = v.read(path)
        data["events"][-1]["state"]["owner"] = "victim"
        export(path, data)
        self.assertEqual(self.passes(), 0)
        export(path, original)
        write(self.root / "mansion.scene", {})
        self.assertEqual(self.passes(), 0)


if __name__ == "__main__":
    unittest.main()
