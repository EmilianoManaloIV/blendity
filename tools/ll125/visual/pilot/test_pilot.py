# SPDX-License-Identifier: GPL-2.0-or-later
"""CPU controls for the disposable pilot. Never launch either editor."""
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import Mock, patch

import pilot as p
from ll125.gallery.legacy import legacy


class Pilot(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name) / "fresh"
        self.gallery = Path(tmp.name) / "gallery"
        self.gallery.mkdir()
        fixture = p.REPO / "tests/fixtures/vg124/mansion.json"
        scene = (p.REPO / "examples/vg124/mansion.scene").read_text(encoding="utf8").encode()
        plan = legacy("mansion", None, p.verify.read(fixture))
        plan.update(id="mansion", hz=60, seed=1126, sha256=p.INPUTS["scene"], version=1,
                    fixtureSha256=p.verify.read(fixture.parent / "manifest.json")["files"]["mansion.json"],
                    camera=dict(resolution=[1920, 1080], verticalFov=60, up=[0, 1, 0],
                                exposureEV=0, jitter=False, autoExposure=False))
        (self.gallery / "mansion.scene").write_bytes(scene)
        (self.gallery / "mansion.json").write_bytes((json.dumps(plan, sort_keys=True, indent=2)+"\n").encode())
        self.run_dir = self.root / "run"

    def test_stage_empty_ticks_and_one_bake(self):
        ids = p.stage(self.root, self.gallery)
        self.assertNotEqual(*ids)
        for tick in ("0", "66"):
            self.assertEqual([], list((self.run_dir / tick).iterdir()))
        with self.assertRaises(FileExistsError):
            p.stage(self.root, self.gallery)
        body = (self.root / (p.NAME + ".scene")).read_bytes()
        self.assertIn(b'object 12 0 "Gallery_mansion_0_Mono"', body)
        self.assertEqual(1, body.count(b"GalleryLamp"))
        self.assertEqual(152, body.count(b"\nv "))
        self.assertTrue((self.root / "unity/Packages" / p.PACKAGE.name / "Editor/LiveLinkClient.cs").is_file())
        self.assertTrue((self.root / "unity/Assets/Editor/MansionPilot.cs").is_file())
        commands = p.commands(self.root)
        self.assertEqual(1, commands.count("bake"))
        self.assertIn("set Render.Samples 1", commands)
        self.assertEqual("livelink start 0", commands[-1])
        self.assertFalse(any(c.startswith(("render ", "saverender")) for c in commands))

    def test_refuse_changed_gallery(self):
        with (self.gallery / "mansion.json").open("ab") as stream:
            stream.write(b" ")
        with self.assertRaises(ValueError):
            p.stage(self.root, self.gallery)
        self.assertFalse(self.root.exists())

    def test_foreign_discovery(self):
        marker = self.gallery / "marker"
        for pid, port in [(1, 12), (2, True), (2, 65536)]:
            marker.write_text(json.dumps(dict(pid=pid, port=port, app="Blendity",
                                              protocol="blendity-livelink/1")))
            with self.assertRaises(ValueError):
                p.discovery(marker, 2)

    @patch.object(p, "card", side_effect=ValueError("bad calibration"))
    @patch.object(p.subprocess, "Popen")
    def test_bad_card_aborts_before_sender(self, popen, card):
        self.run_dir.mkdir(parents=True)
        (self.root / "card.ready").touch()
        popen.return_value.poll.return_value = None
        with self.assertRaisesRegex(ValueError, "bad calibration"):
            p.supervise(self.root, float("inf"), "unity", "editor", [])
        popen.assert_called_once()
        self.assertTrue((self.run_dir / "pilot.abort").exists())
        popen.return_value.wait.assert_called_once()

    @patch.object(p, "card", return_value={})
    def simulate(self, complete, card):
        p.stage(self.root, self.gallery)
        (self.root / "card.ready").touch()
        p.write(self.root / "prefs/livelink.json", dict(pid=8, port=31, app="Blendity",
                                                       protocol="blendity-livelink/1"))
        unity = Mock(returncode=0)
        unity.poll.side_effect = lambda: 0 if (self.root / "sender.exited").exists() else None
        sender = Mock(returncode=0, pid=8)
        sender.poll.side_effect = lambda: 0 if (self.root / "port").exists() else None
        launch = dict(unity=unity, sender=sender).__getitem__
        if complete:
            (self.run_dir / "66/ack.json").touch()
            (self.root / "receiver.done").touch()
        p.coordinate(self.root, float("inf"), launch)

    def test_early_exit_missing_ack(self):
        with self.assertRaisesRegex(ValueError, "missing ACK"):
            self.simulate(False)
        self.assertFalse((self.root / "sender.exited").exists())

    def test_final_ack_drains_after_sender(self):
        self.simulate(True)
        self.assertTrue((self.root / "sender.exited").exists())
        self.assertEqual(31, p.verify.read(self.root / "port"))

    def test_timeout_abort_and_dead_peer(self):
        self.run_dir.mkdir(parents=True)
        with self.assertRaisesRegex(ValueError, "deadline"):
            p.wait_for(self.run_dir, -1, {}, lambda: True)
        with self.assertRaisesRegex(ValueError, "early"):
            p.wait_for(self.run_dir, float("inf"), {"unity": Mock()}, lambda: True)
        (self.run_dir / "66").mkdir()
        (self.run_dir / "66/receiver.abort").touch()
        with self.assertRaisesRegex(ValueError, "aborted"):
            p.wait_for(self.run_dir, float("inf"), {}, lambda: True)

    def test_native_files_bound_to_both_ids(self):
        records = []
        ids = ["a"*32, "b"*32]
        for tick, nonce in zip((0, 66), ids):
            folder = self.run_dir / str(tick)
            folder.mkdir(parents=True)
            record = dict(prepare=dict(tick=tick, capture_id=nonce))
            for role, names in (("sender", ("reference.exr", "reference.png")),
                                ("receiver", ("receiver.linear.rgb", "receiver.png"))):
                record[role] = {}
                for key, name in zip(("linear_sha256", "display_sha256"), names):
                    (folder / name).write_text(name+nonce)
                    record[role][key] = p.verify.digest(folder / name)
            records.append(record)
        p.check_images(self.run_dir, records, ids)
        with self.assertRaises(ValueError):
            p.check_images(self.run_dir, records, ids[::-1])
        (self.run_dir / "66/receiver.png").write_bytes(b"changed")
        with self.assertRaisesRegex(ValueError, "receiver.png"):
            p.finish(self.root, self.gallery, ids, lambda run: records, None)
        self.assertTrue((self.run_dir / "pilot.abort").exists())
        self.assertFalse((self.root / "diagnostic.json").exists())


if __name__ == "__main__":
    unittest.main()
