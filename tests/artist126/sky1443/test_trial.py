# SPDX-License-Identifier: GPL-2.0-or-later
"""CPU controls for 1443.

Each independent block must cover the same controls in randomized order. Check
isolated projects, bridge-free and linked staging, world framing and link counts.
Reject absent, stale or inconsistent PID, version, scene, render, sky, save,
teardown and receiver evidence. Distinguish missing shutdown logs from quiet
logs. Count each adjacent pair across repeated, mixed and interrupted warnings.
Machine reservation and process controls belong to the supervisor tests.
"""

from collections import Counter
import hashlib
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

from tools.artist126.hub.sky1443 import trial
from tools.artist126.hub.textures1418 import check


VERSION = "4.7.2-stable (official)"
HELLO = {"t": "client", "app": "Godot " + VERSION, "bridge": "1.2.6"}
ARM = ("linked", (256, 128), False, True)


def identity(arm):
    return arm["kind"], tuple(arm["sizes"]), arm["detach"], arm["save"]


def observation(arm):
    linked = arm["kind"] == "linked"
    arm = dict(arm, port=29570 if linked else 0)
    rows = []
    for index, size in enumerate(arm["sizes"]):
        start = 12 + 10 * index
        row = dict(start=start, end=start + 8, size=size,
                   world="" if arm["kind"] == "blank" else "/root/Trial/World",
                   sky=str(100 + index) if size else "", rid=str(800 + index) if size else "",
                   alive=[True] * (index + 1) if size else [])
        if linked:
            row["counts"] = {"sync": 1, "world": 1, "sync_end": 1}
        rows.append(row)
    rows[-1]["held"] = rows[-1]["alive"].copy()
    detached = arm["detach"]
    report = dict(pid=420, version=VERSION, editor=True, scene="61", plan=arm,
                  samples=rows, frame=rows[-1]["end"] + (8 if detached else 0),
                  detached=detached, children=0 if detached or arm["kind"] == "blank" else 1,
                  alive=[False] * len(rows[-1]["alive"]) if detached else rows[-1]["alive"].copy(),
                  hash="b" * 64 if arm["save"] else "a" * 64)
    hellos = [HELLO.copy() for _ in rows] if linked else []
    return report, arm, 420, "a" * 64, report["hash"], hellos


class TrialTest(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name).resolve()
        self.arms = trial.plan()
        self.controls = {identity(arm): arm for arm in self.arms if arm["block"] == 0}

    def test_three_shuffled_complete_blocks(self):
        expected = [
            ("blank", (0,), False, False), ("saved", (256,), False, False),
            ("linked", (256, 256), False, True), ARM,
        ]
        for kind in ("native", "linked"):
            expected.extend((kind, (size,), False, False) for size in (0, 128, 256))
            expected.append((kind, (256,), True, False))
        self.assertEqual(len(self.arms), 36)
        orders = []
        for block in range(3):
            arms = self.arms[block * 12:block * 12 + 12]
            self.assertEqual([(a["block"], a["index"]) for a in arms],
                             [(block, index) for index in range(12)])
            order = tuple(map(identity, arms))
            self.assertEqual(Counter(order), Counter(expected))
            orders.append(order)
        self.assertEqual(len(set(orders)), 3)
        self.assertEqual(self.arms, trial.plan())

    def test_separate_projects_and_exact_inputs(self):
        bridge = Path("bridges/godot/addons/blendity_livelink").resolve()
        saved = self.root / "saved.tscn"
        saved.write_bytes(b"[gd_scene format=3]\n[node name=\"Saved\" type=\"Node3D\"]\n")
        original = saved.read_bytes()
        with patch.object(trial, "SAVED", hashlib.sha256(original).hexdigest()):
            for index, arm in enumerate(self.controls.values()):
                with self.subTest(arm=arm):
                    root = self.root / str(index)
                    project = trial.stage(root, arm, bridge, saved)
                    self.assertEqual(project, root / "project")
                    settings = (project / "project.godot").read_text()
                    self.assertIn('renderer/rendering_method="gl_compatibility"', settings)
                    self.assertIn('enabled=PackedStringArray("res://addons/observer/plugin.cfg")', settings)
                    addons = project / "addons"
                    expected = {"observer"}
                    if arm["kind"] == "linked":
                        expected.add("blendity_livelink")
                        copied = addons / "blendity_livelink"
                        self.assertEqual((copied / "link_client.gd").read_bytes(),
                                         (bridge / "link_client.gd").read_bytes())
                    self.assertEqual({p.name for p in addons.iterdir()}, expected)
                    self.assertEqual((addons / "observer/observer.gd").read_bytes(),
                                     (trial.HERE / "observer.gd").read_bytes())
                    scene = project / "trial.tscn"
                    if arm["kind"] == "saved":
                        self.assertEqual(scene.read_bytes(), original)
                    else:
                        self.assertIn('name="Trial" type="Node3D"', scene.read_text())
                        self.assertNotIn("WorldEnvironment", scene.read_text())
                    with self.assertRaises(FileExistsError):
                        trial.stage(root, arm, bridge, saved)
        self.assertEqual(saved.read_bytes(), original)

    def test_reject_reused_or_untrusted_inputs(self):
        saved = self.root / "saved.tscn"
        saved.write_bytes(b"wrong scene")
        arm = self.controls[("saved", (256,), False, False)]
        with self.assertRaisesRegex(ValueError, "fixture"):
            trial.stage(self.root / "bad", arm, None, saved)
        self.assertFalse((self.root / "bad/project/trial.tscn").exists())
        for path, candidate in [(Path("relative"), arm), (self.root / "wrong", dict(arm, block=3))]:
            with self.assertRaises(ValueError):
                trial.stage(path, candidate, None, saved)

    def test_wire_is_one_zero_object_snapshot_per_connection(self):
        for size, mode in [(0, "color"), (128, "gradient"), (256, "gradient")]:
            with self.subTest(size=size):
                wire = trial.snapshot(size)
                self.assertIsInstance(wire, bytes)
                self.assertTrue(wire.endswith(b"\n"))
                self.assertEqual(list(map(json.loads, wire.splitlines())), [
                    {"t": "sync", "scene": "Sky1443", "objects": 0},
                    {"t": "world", "mode": mode}, {"t": "sync_end"},
                ])

    def test_complete_observations_for_every_arm(self):
        for arm in self.arms:
            with self.subTest(arm=arm):
                trial.validate(*observation(arm))

    def test_reject_stale_or_incomplete_process_and_scene(self):
        for field, value in [
            ("pid", 419), ("version", "4.7.1-stable (official)"), ("editor", False),
            ("scene", ""), ("scene", "0"), ("plan", self.arms[-1]), ("hash", "c" * 64),
            ("samples", []), ("detached", True), ("frame", 10), ("alive", []),
        ]:
            with self.subTest(field=field):
                args = observation(self.controls[ARM])
                args[0][field] = value
                with self.assertRaises(ValueError):
                    trial.validate(*args)
        for arm in (self.controls[ARM], self.controls[("blank", (0,), False, False)]):
            report, arm, pid, before, after, hellos = observation(arm)
            wrong_before = after if arm["save"] else "c" * 64
            with self.assertRaisesRegex(ValueError, "save"):
                trial.validate(report, arm, pid, wrong_before, after, hellos)

    def test_reject_bad_frames_resource_or_receiver(self):
        for field, value in [
            ("start", 19), ("end", 29), ("size", 256), ("world", ""), ("sky", ""),
            ("sky", "100"), ("rid", "0"), ("rid", "800"), ("alive", [True, False]),
            ("held", []), ("held", [False, "unknown"]),
            ("counts", {"sync": 1, "world": 1}), ("counts", {"sync": 1, "world": 2, "sync_end": 1}),
        ]:
            with self.subTest(field=field, value=value):
                args = observation(self.controls[ARM])
                args[0]["samples"][1][field] = value
                with self.assertRaises(ValueError):
                    trial.validate(*args)

    def test_reject_negative_frame_or_extra_sky_in_no_sky_control(self):
        for kind in ("blank", "native", "linked"):
            for field, value in [("start", -1), ("sky", "100"), ("rid", "800")]:
                with self.subTest(kind=kind, field=field):
                    args = observation(self.controls[(kind, (0,), False, False)])
                    args[0]["samples"][0][field] = value
                    with self.assertRaises(ValueError):
                        trial.validate(*args)

    def test_reject_early_or_unfinished_teardown(self):
        arm = self.controls[("native", (256,), True, False)]
        for field, value in [("frame", 27), ("children", 1), ("detached", False)]:
            with self.subTest(field=field):
                args = observation(arm)
                args[0][field] = value
                with self.assertRaises(ValueError):
                    trial.validate(*args)

    def test_reject_missing_extra_or_wrong_connections(self):
        report, arm, pid, before, after, hellos = observation(self.controls[ARM])
        for invalid in ([], hellos[:1], hellos + [HELLO], [HELLO, dict(HELLO, t="world")],
                        [HELLO, dict(HELLO, app="Godot 4.7.1-stable (official)")],
                        [HELLO, dict(HELLO, app="Godot 4.7.20-stable (official)")],
                        [HELLO, dict(HELLO, bridge="1.2.5")]):
            with self.subTest(hellos=invalid):
                with self.assertRaises(ValueError):
                    trial.validate(report, arm, pid, before, after, invalid)
        report, arm, pid, before, after, _ = observation(self.controls[("blank", (0,), False, False)])
        with self.assertRaises(ValueError):
            trial.validate(report, arm, pid, before, after, hellos)

    def test_disjoint_pairs_in_mixed_shutdown_log(self):
        path = self.root / "godot.log"
        header = check.VERSION + "\nOpenGL API 3.3.0 - Compatibility - Using Device: NVIDIA - RTX\n"
        with self.assertRaises(FileNotFoundError):
            check.inspect(path)
        path.write_text(header)
        self.assertEqual(check.inspect(path)["status"], "quiet")
        allocations = {99: 349524, 36: 87380, 35: 87380, 34: 349524, 33: 349524,
                       32: 349524, 31: 349524, 41: 84, 40: 349524, 42: 349524}
        tail = "".join(f"ERROR: Texture with GL ID of {key}: leaked {size} bytes.\n{check.ORIGIN}\n"
                       for key, size in allocations.items())
        path.write_text(header + tail)
        row = check.inspect(path)
        self.assertEqual(row["status"], "leak")
        self.assertEqual(row["allocations"], allocations)
        self.assertEqual(trial.pairs(row["allocations"]), {349524: 2, 87380: 1})
        self.assertEqual(trial.pairs({1: 87380, 2: 87380, 3: 87380, 5: 87380}), {349524: 0, 87380: 1})
        self.assertEqual(trial.pairs({1: 87380, 2: 349524, 3: 87380}), {349524: 0, 87380: 0})
        self.assertEqual(trial.pairs({}), {349524: 0, 87380: 0})
        path.write_text(header + tail + "ERROR: interrupted\n")
        self.assertEqual(check.inspect(path)["status"], "review")
