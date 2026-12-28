# SPDX-License-Identifier: GPL-2.0-or-later
import tempfile
import unittest
from pathlib import Path

import check_room as checks
import godot_room as runner


class Reject(unittest.TestCase):
    def test_reuse(self):
        with tempfile.TemporaryDirectory() as tmp:
            with self.assertRaises((FileExistsError, ValueError)):
                runner.prepare(Path(tmp))

    def test_project(self):
        with tempfile.TemporaryDirectory() as tmp:
            parent = Path(tmp)
            (parent / "project.godot").touch()
            with self.assertRaises(ValueError):
                runner.prepare(parent / "trial")
            self.assertFalse((parent / "trial").exists())

    def test_trial_drift(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp) / "new"
            runner.prepare(root)
            probe = root / "godot" / runner.PROBE
            runner.identity(root, probe, probe)
            with self.assertRaises(FileNotFoundError):
                runner.verify(root, probe, probe, False)
            probe.write_text("changed")
            with self.assertRaisesRegex(ValueError, "wrong probe"):
                runner.identity(root, probe, probe)

    def test_uv(self):
        for channel in [([], 0, True), ([], 3, False), ([[0, 0]]*3, 3, True),
                        ([[0, 0], [1, 0], [float("nan"), 1]], 3, True)]:
            with self.subTest(channel=channel), self.assertRaises(ValueError):
                checks.channel(channel, 3)
        with self.assertRaises(ValueError):
            checks.channel([[], 3, False], 3, optional=True)

    def test_collapsed_ramp(self):
        uv = [[0, 0], [1, 0], [0, 1]]
        for height, expected in [(0, "collapsed geometry"), (1, "flat UV")]:
            with self.assertRaisesRegex(ValueError, expected):
                checks.triangles(checks.fixture.ramp_mesh(), 0, [[-.5, 0, 0], [.5, 0, 0], [0, height, 0]],
                                 [0, 1, 2]*8, uv, [[0, 0], [1, 0], [2, 0]])

    def test_bad_ceiling(self):
        a, b, c, d = face = ((4, 3.5, -3), (4, 3.5, 3), (-4, 3.5, 3), (-4, 3.5, -3))
        for pieces in [((a, c, b), (a, d, c)), ((a, b, c), (a, b, d))]:
            with self.assertRaisesRegex(ValueError, "winding"):
                checks.coverage(face, pieces)

    def test_map(self):
        manifest = runner.smoke.read(runner.BRIDGE.parents[3] / "examples/artist126/room/room.json")
        ceiling = manifest["materials"]["2"]
        for missing, base in [(False, {}), (False, checks.image(manifest, "Assets/room/wall/albedo.png")),
                              (True, checks.image(manifest, "Assets/room/ceiling/albedo.png"))]:
            with self.assertRaisesRegex(ValueError, "wrong base"):
                checks.material(dict(name="Office Ceiling", base=base), ceiling, manifest, missing)

    def test_nodes(self):
        links = {str(k): str(k) for k in (10, 11, 20, 21, 22, 23, 30, 40, 41)}
        parents = {"11": "10", "21": "20", "22": "21", "23": "21"}
        rows = [dict(id=int(k), instance=v, parent=parents.get(k, "root"), owned=True, kind="MeshInstance3D")
                for k, v in links.items()]
        rows.append(dict(id=0, instance="root", parent="scene", owned=True))
        report = dict(nodes=rows, links=links, root="root", scene="scene", family=["helper"], remaining=["helper"])
        with self.assertRaisesRegex(ValueError, "surviving"):
            checks.inventory(report, 2)
        report["remaining"] = []
        rows.append(dict(id=0, instance="helper", parent="root", owned=True))
        with self.assertRaisesRegex(ValueError, "surviving"):
            checks.inventory(report, 2)
        rows[-1]["owned"] = False
        with self.assertRaisesRegex(ValueError, "unowned"):
            checks.inventory(report, 2)

    def test_resync_with_replaced_counts(self):
        request = dict(run="trial", port=1234, sender=1)
        receipt = dict(connections=[request, dict(request, sender=2)], pid=3, run="trial")
        report = dict(stage=0, editor=True, pid=3, request=request, port=1234, scene="4", title="room",
                      binding=dict(session="a", peer="b", scene="c"), commits=2,
                      counts=dict(sync=1, sync_end=1, mesh=3))
        with self.assertRaisesRegex(ValueError, "unexpected sync"):
            checks.check({}, receipt, [report, {}, {}])

    def test_stale(self):
        request = dict(run="current", port=1234, sender=1)
        receipt = dict(connections=[request, dict(request, sender=2)], pid=3, run="current")
        report = dict(stage=0, editor=True, pid=3, request=dict(request, run="stale"))
        with self.assertRaisesRegex(ValueError, "stale"):
            checks.check({}, receipt, [report, {}, {}])
