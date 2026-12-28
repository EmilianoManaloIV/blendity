# SPDX-License-Identifier: GPL-2.0-or-later
"""Round 1334 offline controls. Synthetic evidence never counts as a native run."""
from datetime import datetime, timedelta
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import MagicMock, patch

HERE = Path(__file__).resolve().parent
with patch.object(sys, "path", [str(HERE.parents[2] / "tools/artist126/hub/paired/blender"), *sys.path]):
    import run as runner


class PairedBlender(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory(dir=HERE)
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name) / "new"

    def test_requires_local_authority_and_fresh_absolute_directory(self):
        with self.assertRaises(ValueError):
            runner.stage(self.root, False)
        self.assertFalse(self.root.exists())
        with self.assertRaises(ValueError):
            runner.stage(Path("relative"), True)
        token = runner.stage(self.root, True)
        with self.assertRaises(FileExistsError):
            runner.stage(self.root, True)
        self.assertEqual(runner.read(self.root / "stage.json"), token)

    def test_expired_hub_slot_refused_and_long_slot_capped(self):
        now = datetime.now().astimezone()
        for days in (-1, 1):
            with patch.dict("os.environ", ROOM126_SLOT_END=(now + timedelta(days=days)).isoformat()):
                if days < 0:
                    with self.assertRaises(ValueError):
                        runner.remaining()
                else:
                    self.assertEqual(runner.remaining(), 150)

    def evidence(self):
        token = runner.stage(self.root, True)
        (self.root / "sender").mkdir()
        info = dict(project="project", branch="main", scene="room", mode="protect",
                    pair126="project/main/room", run="run1", port=23000)
        runner.write(self.root / "sender/connect.json", info)
        runner.write(self.root / "sender/receipt.json", dict(info, exit=0))
        ready = dict(t="catalog126", v=1, action="ready", project="p", branch="b", scene="s",
                     revision="10", session="socket-1", peer="blender-a", destination="d" * 32)
        reverse = dict(ready, action="reverse", owner="17", event="1")
        local = dict(stage=token, version="5.0", states=["live", "unlink", "live"],
                     interrupted=[10, 11], retained=["a" * 32, "b" * 32],
                     events=[ready, reverse, dict(reverse, action="cancel")])
        parents = {10: 0, 11: 10, 12: 10, 20: 0, 21: 20, 22: 21, 23: 21, 30: 0, 40: 0, 41: 0}
        objects = {str(k): dict(parent=p, name="Baked Staircase" if k == 23 else str(k))
                   for k, p in parents.items()}
        live = dict(stage=token, version="5.0", run="run1", inventory=list(objects), objects=objects,
                    ready=dict(ready, project="project", branch="main", scene="room", session="live"))
        runner.write(self.root / "local.json", local)
        runner.write(self.root / "live.json", live)
        runner.validate(self.root)

    def test_rejects_mixed_partial_and_mismatched_reports(self):
        self.evidence()
        for file, field, value in (
            ("sender/receipt", "exit", 1), ("live", "stage", "other"), ("live", "inventory", ["10"]),
            ("live", "run", "other"), ("local", "states", ["live"] * 3),
            ("local", "retained", ["a", "a"]), ("local", "interrupted", [10, 10]),
        ):
            path = self.root / (file + ".json")
            original = path.read_bytes()
            with self.subTest(file=file, field=field), self.assertRaises(ValueError):
                path.write_text(json.dumps({**runner.read(path), field: value}), encoding="utf8")
                runner.validate(self.root)
            path.write_bytes(original)

    def test_cancel_must_match_reverse_and_both_need_context(self):
        self.evidence()
        path = self.root / "local.json"
        local = runner.read(path)
        for events in (local["events"][:2], [*local["events"][:2], dict(local["events"][2], event="2")],
                       [dict(e, destination="") for e in local["events"]]):
            with self.subTest(events=events), self.assertRaises(ValueError):
                path.write_text(json.dumps(dict(local, events=events)), encoding="utf8")
                runner.validate(self.root)

    def test_every_reopened_scene_is_bound_to_completion(self):
        self.evidence()
        folder = self.root / "local"
        folder.mkdir()
        for name in ("restore", "unlink", "reverse", "recovery"):
            (folder / (name + ".blend")).write_bytes(b"synthetic")
        complete = runner.hashes(self.root)
        for path in folder.glob("*.blend"):
            path.write_bytes(b"changed")
            self.assertNotEqual(complete, runner.hashes(self.root))
            path.write_bytes(b"synthetic")
        (folder / "restore.blend").unlink()
        with self.assertRaises(FileNotFoundError):
            runner.hashes(self.root)

    def test_only_local_launch_receives_removal_permission(self):
        sender = MagicMock()
        args = MagicMock(blender="blender", exe="sender", allow_disposable_removal=True)
        with patch.dict(sys.modules, pairbase=sender), patch.object(sys, "path", sys.path.copy()), \
                patch.object(runner, "remaining", return_value=90), \
                patch.object(runner.subprocess, "run") as launch:
            # No live result. Both commands must be isolated and completion must fail.
            def simulate(cmd, **kw):
                if kw["cwd"].name == "local":
                    sender.start.assert_not_called()
                    runner.write(self.root / "local.json", {})
            launch.side_effect = simulate
            with self.assertRaises(FileNotFoundError):
                runner.run(self.root, args)
        self.assertFalse((self.root / "complete.json").exists())
        self.assertEqual(launch.call_count, 2)
        for kind, call in zip(("local", "live"), launch.call_args_list):
            cmd, = call.args
            self.assertEqual(call.kwargs["cwd"], self.root / kind)
            self.assertEqual(call.kwargs["timeout"], 90)
            self.assertTrue({"--background", "--factory-startup", "--disable-autoexec"} <= set(cmd))
            self.assertEqual("--allow-disposable-removal" in cmd, kind == "local")
