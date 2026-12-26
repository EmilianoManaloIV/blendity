# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline acceptance for disposable Unity paired room staging and proof."""

from copy import deepcopy
import hashlib
import json
from pathlib import Path
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch


ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "tools/artist126/hub/paired/unity"))
import paired


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def files(directory):
    return {path.relative_to(directory).as_posix(): digest(path)
            for path in directory.rglob("*") if path.is_file()}


def proof_sample():
    info = dict(v=1, run="a" * 32, sender=135, port=49751, project="b" * 32,
                branch="c" * 32, scene="d" * 32, mode="protect")
    info["pair126"] = "/".join(info[key] for key in ("project", "branch", "scene"))
    receipt = dict(token="e" * 32, pids=[283, 322])
    room = [letter * 32 + ":" + "AB" * 32 + ":" + "CD" * 32 for letter in "bcd"]
    assets = [letter * 32 + ":" + "BE" * 32 + ":" + "EF" * 32 for letter in "ace"]
    owners = [10, 11, 12, 20, 21, 22, 23, 30, 40, 41]
    live = dict(token=receipt["token"], pid=283, run=info["run"], pair=info["pair126"],
                session="paired-peer", revision="1", days=7, owners=owners, room=room)
    first = dict(token=receipt["token"], pid=283, bundle="AC" * 32, assets=assets,
                 state="interrupted-restored-unlinked-packed", destination="unity_" + "a" * 32)
    reverse = dict(t="catalog126", v=1, project="fixture", branch="local", scene="cases",
                   peer="unity-batch", session="reload", destination=first["destination"],
                   revision="5", action="reverse", owner="71", event="2")
    reload = dict(first, pid=322, state="committed-pinned-reverse-cancel", owners=owners, room=room,
                  events=[json.dumps(reverse), json.dumps(dict(reverse, action="cancel"))])
    return deepcopy(receipt), deepcopy(info), deepcopy(live), deepcopy(first), deepcopy(reload)


class PairedUnityStagingTest(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory(prefix="pairunity-1332-")
        self.addCleanup(scratch.cleanup)
        self.scratch = Path(scratch.name).resolve()

    def test_stages_the_standard_room_with_a_separate_production_bridge_copy(self):
        source = ROOT / "bridges/unity/com.blendity.livelink"
        before = files(source)
        trial = self.scratch / "fresh trial"
        paired.stage(trial)
        project = trial / "room/unity"
        embedded = files(project / "Packages/com.blendity.livelink")
        self.assertEqual(embedded.pop("Editor/PairProbe.cs"), digest(paired.PROBE))
        self.assertEqual(embedded, before)
        self.assertEqual(files(source), before)
        self.assertTrue((project / "ProjectSettings").is_dir())
        self.assertTrue((project / "Packages/manifest.json").is_file())
        room_scene = trial / "room/source/room.scene"
        self.assertIn('scene "Artist 1.2.6 Room"', room_scene.read_text(encoding="utf-8"))
        self.assertEqual(paired.ROOM_OWNERS, sorted(int(line.split()[1]) for line in
                         room_scene.read_text(encoding="utf-8").splitlines() if line.startswith("object ")))
        self.assertEqual(set(files(trial)).intersection(
            {"connect.json", "first.permit", "reload.permit", "receipt.json"}), set())

    def test_staging_refuses_existing_destinations_and_protects_project_ancestors(self):
        occupied = self.scratch / "existing trial"
        occupied.mkdir()
        (occupied / "keep.txt").write_text("keep", encoding="utf-8")
        with self.assertRaises((FileExistsError, ValueError)):
            paired.stage(occupied)
        self.assertEqual([item.name for item in occupied.iterdir()], ["keep.txt"])

        for marker in (".git", "Assets", "ProjectSettings", "project.godot", "Game.uproject",
                       "shot.blend", "room.scene"):
            with self.subTest(marker=marker):
                parent = self.scratch / ("parent-" + marker)
                parent.mkdir()
                (parent / marker).touch()
                trial = parent / "trial"
                with self.assertRaises(ValueError):
                    paired.stage(trial)
                self.assertFalse(trial.exists())

    def test_requires_explicit_local_authorization_before_any_fixture_write(self):
        trial = self.scratch / "unauthorized"
        for authorization in (False, 1):
            with self.subTest(authorization=authorization), patch.object(paired, "stage") as stage:
                with self.assertRaisesRegex(ValueError, "authorize-fixture"):
                    paired.run(trial, self.scratch / "sender", self.scratch / "unity", authorization, 1)
                stage.assert_not_called()
                self.assertFalse(trial.exists())


class PairedUnityEvidenceTest(unittest.TestCase):
    def test_valid_evidence_binds_live_and_restart_processes_to_one_trial(self):
        paired.validate(*proof_sample())

    def test_malformed_connection_identity_and_stale_processes_are_rejected(self):
        for report, field, value in (
            (1, "port", 0), (1, "sender", -1), (1, "v", True),
            (1, "project", "elsewhere"), (2, "pair", "other/scope/scene"),
            (2, "run", "c" * 32), (3, "token", "f" * 32),
            (4, "pid", 283), (0, "pids", [283, 283]),
        ):
            with self.subTest(report=report, field=field, value=value):
                sample = proof_sample()
                sample[report][field] = value
                with self.assertRaises(ValueError):
                    paired.validate(*sample)

    def test_matching_incomplete_or_extra_inventories_cannot_pass(self):
        for owners in (paired.ROOM_OWNERS[1:], paired.ROOM_OWNERS + [42]):
            sample = proof_sample()
            sample[2]["owners"] = sample[4]["owners"] = owners
            with self.assertRaisesRegex(ValueError, "room inventory"):
                paired.validate(*sample)

    def test_reload_rejects_missing_inventory_changed_guids_and_lost_retained_assets(self):
        for report, field, change in (
            (2, "owners", lambda values: values[:-1]),
            (4, "room", lambda values: [values[1], *values[1:]]),
            (4, "assets", lambda values: values[1:]),
            (4, "assets", lambda values: [values[0][:-1] + "0", *values[1:]]),
            (4, "destination", lambda value: value[:-1] + "f"),
        ):
            with self.subTest(report=report, field=field):
                sample = proof_sample()
                sample[report][field] = change(sample[report][field])
                with self.assertRaises(ValueError):
                    paired.validate(*sample)

    def test_requires_protected_restore_unlink_committed_recovery_and_scoped_cancellation(self):
        for report, field, value in (
            (3, "state", "interrupted"), (4, "state", "committed"),
            (4, "bundle", "ED" * 32), (4, "events", []),
        ):
            with self.subTest(report=report, field=field):
                sample = proof_sample()
                sample[report][field] = value
                with self.assertRaises(ValueError):
                    paired.validate(*sample)
        for event_index, field, value in ((0, "owner", "72"), (1, "action", "reverse"),
                                          (1, "session", "other"), (1, "event", "3")):
            with self.subTest(event=event_index, field=field):
                sample = proof_sample()
                event_list = sample[4]["events"]
                event_list[event_index] = json.dumps(dict(json.loads(event_list[event_index]), **{field: value}))
                with self.assertRaises(ValueError):
                    paired.validate(*sample)

    def test_fresh_verification_rejects_missing_or_changed_files_and_wrong_sender_receipt(self):
        receipt, info, live, first, reload = proof_sample()
        with tempfile.TemporaryDirectory(prefix="pairunity-proof-") as directory:
            trial = Path(directory).resolve()
            assets = trial / "room/unity/Assets"
            assets.mkdir(parents=True)
            for name in ("Room", "Cases"):
                (assets / (name + ".unity")).write_text(name, encoding="utf-8")
            sender = trial / "sender.exe"
            unity = trial / "unity.exe"
            sender.write_bytes(b"offline sender stand-in")
            unity.write_bytes(b"offline Unity stand-in")
            (trial / "sender").mkdir()
            reports = {"live.json": live, "first.json": first, "reload.json": reload,
                       "connect.json": info, "sender/receipt.json": dict(info, exit=0)}
            for name, report in reports.items():
                (trial / name).write_text(json.dumps(report), encoding="utf-8")
            receipt.update(bridge=files(ROOT / "bridges/unity/com.blendity.livelink"),
                           probe=digest(paired.PROBE), unity=digest(unity), sender=digest(sender),
                           scenes={file.stem: digest(file) for file in assets.iterdir()},
                           proof={name: digest(trial / name) for name in reports})
            (trial / "receipt.json").write_text(json.dumps(receipt), encoding="utf-8")
            # The other worker owns the real sender verifier. Stub its return at the consumer boundary.
            with patch.dict(sys.modules, {"pairbase": SimpleNamespace()}):
                source = sys.modules["pairbase"]
                with patch.object(source, "verify", create=True, return_value=reports["sender/receipt.json"]) as verify:
                    paired.verify(trial, sender, unity)
                    verify.assert_called_once_with(trial / "sender", sender)
                    verify.return_value = dict(info, run="f" * 32)
                    with self.assertRaisesRegex(ValueError, "sender receipt"):
                        paired.verify(trial, sender, unity)
                    verify.return_value = reports["sender/receipt.json"]
                    (assets / "Room.unity").write_text("changed room", encoding="utf-8")
                    with self.assertRaisesRegex(ValueError, "drift"):
                        paired.verify(trial, sender, unity)
                    (assets / "Room.unity").write_text("Room", encoding="utf-8")
                    (trial / "reload.json").unlink()
                    with self.assertRaises((FileNotFoundError, ValueError)):
                        paired.verify(trial, sender, unity)


if __name__ == "__main__":
    unittest.main()
