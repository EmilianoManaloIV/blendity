# SPDX-License-Identifier: GPL-2.0-or-later
"""Synthetic persistence controls only. No editors are launched."""
from contextlib import contextmanager
from copy import deepcopy
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import Mock, patch

import checks
import run


def observations():
    parents = {10: 0, 11: 10, 20: 0, 21: 20, 22: 21, 23: 21, 30: 0, 40: 0, 41: 0}
    objects = {str(i): dict(name="Baked Staircase" if i == 23 else str(i), parent=p)
               for i, p in parents.items()}
    image = dict(texture=4, pixels=[[70, 30, 20]])
    slot = dict(index=1, key="ceiling", maps={"Base_Map": image})
    uv = {"UVMap": [[0, 0], [1, 0], [0, 1]]}
    meshes = {k: dict(binding=k, uv=deepcopy(uv), wire=None, slots={}) for k in ("10", "20", "30")}
    for k in ("10", "20"):
        meshes[k]["slots"]["Office Ceiling"] = deepcopy(slot)
    durable = dict(pair="room", owners={k: ["MESH", "mesh", k] for k in objects},
                   geometry={k: "stamp" + k for k in meshes})
    offline = dict(pid=44, run="trial", mirror="mirror", version="5", objects=objects,
                   meshes=meshes, durable=durable)
    final = deepcopy(offline)
    final["request"] = dict(run=final.pop("run"))
    final["pid"] = 33
    for key, obj in final["objects"].items():
        obj["uid"] = int(key)
    for mesh in final["meshes"].values():
        mesh["wire"] = uv
    return final, offline


class SavedData(unittest.TestCase):
    def test_reopened_room_matches_without_session_ids_or_sender_wire(self):
        final, offline = observations()
        checks.check_reopen(final, offline, 44, {11, 22})
        for path, replacement in [
            ("run", "another"), ("version", "4"), ("mirror", "foreign"), ("pid", 45),
            ("objects.12", dict(name="Staircase", parent=10)), ("objects.23.parent", 10),
            ("durable.pair", ""), ("durable.owners.10", ["MESH", "mesh", "20"]),
            ("durable.geometry.10", "different"), ("meshes.10.binding", "20"),
            ("meshes.10.uv.UVMap", [[0, 1], [1, 0], [0, 1]]),
            ("meshes.10.slots.Office Ceiling.index", 2),
            ("meshes.10.slots.Office Ceiling.key", "copy"),
            ("meshes.10.slots.Office Ceiling.maps", {}),
            ("meshes.10.slots.Office Ceiling.maps.Base_Map.pixels", [[71, 30, 20]]),
        ]:
            changed = deepcopy(offline)
            *parents, field = path.split(".")
            target = changed
            for key in parents:
                target = target[key]
            target[field] = replacement
            with self.subTest(path=path), self.assertRaises(ValueError):
                checks.check_reopen(final, changed, 44, {11, 22})
        del offline["objects"]["23"]
        with self.assertRaisesRegex(ValueError, "inventory"):
            checks.check_reopen(final, offline, 44, {11, 22})

    def test_neither_sender_nor_first_blender_can_report_reopening(self):
        final, offline = observations()
        for pid in (11, 22, 33, 0):
            with self.subTest(pid=pid), self.assertRaisesRegex(ValueError, "process"):
                checks.check_reopen(final, dict(offline, pid=pid), pid, {11, 22})


class Lifecycle(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name) / "trial"
        self.script = Path(__file__).resolve()
        self.events = []

    @contextmanager
    def child(self, args, **kwargs):
        offline = "--reopen" in args
        self.assertEqual("--offline-mode" in args, offline)
        self.assertEqual("--persist" in args, self.persist and not offline)
        if offline:
            self.assertEqual(self.events, ["live", 0, 1, "exit"])
            for name in ("source", "sender"):
                self.assertFalse((self.root / name).exists())
            self.events.append("offline")
            run.smoke.publish(self.root / "offline.json", observations()[1])
        else:
            self.events.append("live")
            (self.root / "ready").write_text("trial")
        yield Mock(pid=44 if offline else 33, wait=Mock(return_value=0))
        self.events.append("exit")

    def send(self, root, sender, epoch, receipt, frames):
        self.events.append(epoch)
        request = dict(sender=11 * (epoch + 1), port=4567, run="trial")
        receipt["connections"].append(request)
        run.smoke.publish(root / f"connect{epoch}.json", request)
        for stage in ([1, 2] if epoch else [0]):
            report = observations()[0] if stage == 2 and self.persist else {}
            report.update(stage=stage, request=request, pid=33)
            run.smoke.publish(root / f"{stage}.json", report)
        if epoch and self.persist:
            (root / "room.blend").write_bytes(b"synthetic")

    def trial(self, persist):
        self.persist = persist
        with patch.object(run.smoke, "child", self.child), patch.object(run.smoke, "send", self.send), \
                patch.object(run.secrets, "token_hex", return_value="trial"):
            run.run(self.root, self.script, self.script, 3000, persist)

    def verify(self, persist=False):
        # Only the persistence part of this synthetic trial has native-shaped data.
        with patch.object(run, "check_stage") as stage, patch.object(run, "check_history") as history:
            run.verify(self.root, self.script, self.script, persist)
            self.assertEqual(stage.call_count, 3)
            history.assert_called_once()

    def test_default_trial_never_reopens_or_earns_persistence(self):
        self.trial(False)
        self.assertEqual(self.events, ["live", 0, 1, "exit"])
        self.verify()
        with self.assertRaisesRegex(ValueError, "persistence"):
            self.verify(True)

    def test_isolated_reopen_and_recheck_even_without_flag(self):
        self.trial(True)
        self.assertEqual(self.events[-2:], ["offline", "exit"])
        self.verify(True)
        for name in ("offline.json", "room.blend"):
            path = self.root / name
            original = path.read_bytes()
            path.write_bytes(original + b" ")
            with self.subTest(name=name), self.assertRaisesRegex(ValueError, "stale offline"):
                self.verify()
            path.write_bytes(original)

    def test_restore_after_partial_detach_or_editor_failure(self):
        self.root.mkdir()
        for name in ("source", "sender", "sender.detached"):
            (self.root / name).mkdir()
        (self.root / "room.blend").write_bytes(b"synthetic")
        with patch.object(run.smoke, "child") as child:
            with self.assertRaisesRegex(ValueError, "occupied"):
                run.reopen(self.root, [], {})
            child.assert_not_called()
            (self.root / "sender.detached").rmdir()
            child.return_value.__enter__.return_value.wait.return_value = 1
            with self.assertRaisesRegex(ValueError, "Blender failed"):
                run.reopen(self.root, [], {})
        for name in ("source", "sender"):
            self.assertTrue((self.root / name).is_dir())
            self.assertFalse((self.root / (name + ".detached")).exists())
