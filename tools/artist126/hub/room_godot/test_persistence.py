# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline controls only. No engine or sender is launched."""
from contextlib import contextmanager
from copy import deepcopy
from pathlib import Path
import tempfile
import unittest
from unittest.mock import Mock, patch

from check_room import check_reopen
import godot_room as runner


def observation(prefix):
    parents = {10: 0, 11: 10, 20: 0, 21: 20, 22: 21, 23: 21, 30: 0, 40: 0, 41: 0}
    links = {str(k): prefix + str(k) for k in parents}
    rows = [dict(instance=prefix+"0", parent=prefix, owned=True, id=0, name="root", kind="Node3D", pair={})]
    for key, parent in parents.items():
        rows.append(dict(instance=links[str(key)], parent=prefix+str(parent), owned=True, id=key,
                         name=str(key), kind="MeshInstance3D" if key in (10, 20, 30) else "Node3D", pair={"scene": "a"}))
    return dict(editor=True, offline=True, run="trial", pid=4, title="room", nodes=rows, links=links,
                scene=prefix, root=prefix+"0", meshes={"10": [], "20": [], "30": []})


class Persistence(unittest.TestCase):
    def setUp(self):
        self.receipt = dict(pid=1, run="trial", connections=[dict(sender=2), dict(sender=3)])
        self.live = observation("live")
        self.offline = observation("new")
        surface = dict(name="Office Ceiling", base={"rgba": "abcd"}, slot=2, positions=[[1, 2, 3]],
                       indices=[0, 1, 2], uv=[[1, 2]], uv2=[[0, 1]])
        self.offline["meshes"]["10"].append(surface)
        self.live["meshes"]["10"].append(deepcopy(dict(surface, uv=[surface["uv"], 1, True],
                                                      uv2=[surface["uv2"], 1, True])))

    def test_new_instances(self):
        check_reopen(self.receipt, self.live, 4, self.offline)

    def test_process(self):
        for changes in (dict(pid=1), dict(pid=2), dict(pid=0), dict(run="old"), dict(editor=False),
                        dict(offline=False), dict(title="other")):
            with self.subTest(changes=changes), self.assertRaises(ValueError):
                check_reopen(self.receipt, self.live, changes.get("pid", 4), dict(self.offline, **changes))

    def test_owners(self):
        for changes in (dict(id=12), dict(id=10), dict(owned=False), dict(parent="new10"), dict(pair={})):
            report = deepcopy(self.offline)
            report["nodes"][3].update(changes)
            with self.subTest(changes=changes), self.assertRaises(ValueError):
                check_reopen(self.receipt, self.live, 4, report)
        self.offline["nodes"].append(dict(self.offline["nodes"][0], instance="helper", parent="new10"))
        with self.assertRaises(ValueError):
            check_reopen(self.receipt, self.live, 4, self.offline)

    def test_saved_surfaces(self):
        for field in self.offline["meshes"]["10"][0]:
            report = deepcopy(self.offline)
            report["meshes"]["10"][0][field] = None
            with self.subTest(field=field), self.assertRaises(ValueError):
                check_reopen(self.receipt, self.live, 4, report)

    def test_runner(self):
        for persist in (False, True):
            with self.subTest(persist=persist), tempfile.TemporaryDirectory() as tmp:
                self.exercise(Path(tmp) / "new", persist)

    def exercise(self, root, persist):
        smoke = runner.smoke
        modes = []
        binary = runner.HERE / "probe.gd"

        @contextmanager
        def editor(args, env, **kwargs):
            mode = env["ROOM126_MODE"]
            modes.append(mode)
            self.assertEqual(args, [binary, "--editor", "--path", root / "godot", "res://trial.tscn"])
            if mode == "offline":
                self.assertTrue((root / "receipt.json").exists())
                smoke.publish(root / "offline.json", dict(self.offline, run=env["ROOM126_TOKEN"]))
            else:
                smoke.publish(root / "ready", dict(pid=1))
            yield Mock(pid=4 if mode == "offline" else 1, wait=Mock(return_value=0))

        def sender(folder, exe, stage, receipt, frames):
            request = dict(sender=stage+2)
            receipt["connections"].append(request)
            smoke.publish(root / f"connect{stage}.json", request)
            smoke.publish(root / f"{stage}.json", dict(self.live, stage=stage))
            if stage:
                smoke.publish(root / "2.json", dict(self.live, stage=2))

        with patch.object(smoke, "child", editor), patch.object(smoke, "send", sender):
            runner.run(root, binary, binary, 3000, persist)
        self.assertEqual(modes, ["save", "offline"] if persist else ["live"])
        with patch.object(runner, "check") as live_gate, patch.object(smoke, "fixture"):
            runner.verify(root, binary, binary, False)
            live_gate.assert_called_once()
            if not persist:
                with self.assertRaisesRegex(ValueError, "did not request"):
                    runner.verify(root, binary, binary, False, True)
                return
            runner.verify(root, binary, binary, False, True)
            for path in ("godot/trial.tscn", "offline.json", "receipt.json"):
                file = root / path
                data = file.read_bytes()
                file.write_bytes(data + b" ")
                with self.assertRaisesRegex(ValueError, "persistence evidence changed"):
                    runner.verify(root, binary, binary, False)
                file.write_bytes(data)
            (root / "persistence.json").unlink()
            with self.assertRaises(FileNotFoundError):
                runner.verify(root, binary, binary, False)
