# SPDX-License-Identifier: GPL-2.0-or-later
"""Synthetic capture controls only. No Unreal or Blendity process."""
from contextlib import contextmanager
from copy import deepcopy
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import Mock, patch

import room126 as probe


SOURCE = probe.REPO / "examples/artist126/room"


def world(stage):
    labels, meshes, images = probe.reference(SOURCE)
    if stage == 2:
        del labels[12]
        del meshes[10][4]
    rows = {k: dict(id=k, actor=f"{k:032X}", label=name, parent=parent)
            for k, (parent, name) in labels.items()}
    rough = images["Assets/room/wall/roughness.png"]
    packed = [[[255, r, 255] for r, _, _ in line] for line in rough["pixels_rgb"]]
    for owner, slots in meshes.items():
        sections = []
        rows[owner].update(asset=f"/Game/Mesh_{owner}", channels=1, sections=sections)
        for slot, (name, faces, color) in slots.items():
            corners = []
            for index, face in enumerate(faces):
                # Fan the two concave stair sides from their bottom back corner.
                if len(face) == 8:
                    pivot = (1, 6)[index]
                    face = face[pivot:] + face[:pivot]
                for i in range(1, len(face)-1):
                    corners.extend([list(face[0]), list(face[i+1]), list(face[i])])
            part = dict(name=name, slot=slot, binding="/Game/" + name.replace(" ", "_"),
                        color=color, pixels="white", corners=corners)
            if slot == 1:
                part.update(pixels=probe.pixels(images["Assets/room/wall/albedo.png"]),
                            normal=probe.pixels(images["Assets/room/wall/normal.png"]),
                            orm=probe.pixels(dict(rough, pixels_rgb=packed)))
            if slot == 2 and stage:
                part.update(pixels=probe.pixels(images[probe.smoke.CEILING]))
            sections.append(part)
    return list(rows.values())


def section(items, slot):
    room = next(row for row in items if row["id"] == 10)
    return next(part for part in room["sections"] if part["slot"] == slot)


class Persistence(unittest.TestCase):
    def setUp(self):
        self.requests = [dict(sender=i, port=12345, run="trial") for i in (2, 3)]
        self.receipt = dict(run="trial", pid=1, connections=self.requests)
        self.final = dict(items=world(2))
        self.proof = dict(run="trial", pid=4)
        self.report = dict(run="trial", pid=4, map="/Game/Room1312", connections=0,
                           messages=0, extras=[], items=deepcopy(self.final["items"])[::-1])
        for row in self.report["items"]:
            for part in row.get("sections", []):
                del part["name"]  # Offline editor cannot read sender names.

    def check(self, **changes):
        probe.check_offline(SOURCE, self.receipt, self.final, self.proof, dict(self.report, **changes))

    def test_reordered_survivors_with_baked_stairs_and_recovered_ceiling(self):
        self.check()

    def test_must_be_disconnected_fresh_editor_on_exact_map(self):
        for changes in [dict(map="/Engine/Maps/Entry"), dict(run="old"), dict(pid=5),
                        dict(messages=1), dict(connections=1)]:
            with self.subTest(changes=changes), self.assertRaises(ValueError):
                self.check(**changes)
        for pid in (1, 2, 3):
            self.proof["pid"] = pid
            with self.subTest(pid=pid), self.assertRaises(ValueError):
                self.check(pid=pid)

    def test_empty_missing_duplicate_and_retained_editable_stair(self):
        items = self.report["items"]
        stair = next(row for row in world(1) if row["id"] == 12)
        for rows in ([], items[:-1], items + items[:1], items + [stair]):
            with self.subTest(count=len(rows)), self.assertRaises(ValueError):
                self.check(items=rows)
        with self.assertRaises(ValueError):
            self.check(extras=["Orphan"])

    def test_changed_guid_label_or_parent(self):
        items = self.report["items"]
        for changes in [dict(actor="A"*32), dict(label="Copy"), dict(parent=10)]:
            with self.subTest(changes=changes), self.assertRaises(ValueError):
                self.check(items=[dict(items[0], **changes), *items[1:]])

    def test_mesh_uv_material_and_recovered_maps_are_required(self):
        for slot, field in [(1, "normal"), (1, "orm"), (2, "pixels"), (2, "binding"),
                            (2, "position"), (2, "uv"), (2, "color")]:
            items = deepcopy(self.report["items"])
            part = section(items, slot)
            if field in ("position", "uv"):
                part["corners"][0][3 if field == "uv" else 0] += 1
            else:
                part[field] = {"binding": "/Game/Other", "color": [0, 0, 0]}.get(field, "white")
            with self.subTest(field=field), self.assertRaises(ValueError):
                self.check(items=items)

    def test_same_binding_cannot_identify_both_floor_and_ceiling(self):
        for capture in (self.final, self.report):
            rows = capture["items"]
            section(rows, 2)["binding"] = section(rows, 0)["binding"]
        with self.assertRaises(ValueError):
            self.check()

    def test_stale_offline_capture_blocks_launch(self):
        with TemporaryDirectory() as folder, patch.object(probe.smoke, "child") as child:
            root = Path(folder)
            (root / "offline.json").touch()
            with self.assertRaisesRegex(ValueError, "stale"):
                probe.reopen(root, [], self.receipt)
            child.assert_not_called()

    def test_mocked_cold_launch_preserves_verified_live_evidence(self):
        with TemporaryDirectory() as folder:
            root = Path(folder) / "trial"
            probe.stage(root)
            sender, editor = Path(folder) / "sender", Path(folder) / "editor"
            sender.touch()
            editor.touch()
            run = probe.smoke.read(root / "stage.json")["run"]
            events = []

            def send(base, binary, index, receipt, frames):
                events.append(f"send{index}")
                request = dict(self.requests[index], run=run)
                receipt["connections"].append(request)
                for stage in ([0] if index == 0 else [1, 2]):
                    probe.smoke.publish(root / f"{stage}.json", dict(
                        pid=1, request=request, stage=stage, messages=50+stage, sync=1,
                        deletes=int(stage == 2), items=world(stage), extras=[],
                        environment=("B" if stage else "A")*32))

            @contextmanager
            def child(args, **kwargs):
                self.assertEqual(args[:2], [editor, root / "Live/Lobby.uproject"])
                if not events:
                    self.assertIn("-RoomSave", args)
                    events.append("live")
                    level = root / probe.LEVEL
                    level.parent.mkdir(exist_ok=True)
                    level.write_bytes(b"mock map")
                    (root / "saved.txt").write_text(run)
                    (root / "ready").touch()
                    pid = 1
                else:
                    self.assertEqual(events, ["live", "send0", "send1", "exit1"])
                    self.assertEqual(args[2], "/Game/Room1312")
                    self.assertIn("-RoomOffline=" + run, args)
                    self.assertNotIn("-RoomSave", args)
                    probe.smoke.publish(root / "offline.json", dict(self.report, run=run))
                    pid = 4
                process = Mock(pid=pid)
                process.wait.return_value = 0
                yield process
                process.wait.assert_called_once()
                events.append(f"exit{pid}")

            with patch.object(probe.smoke, "send", send), patch.object(probe.smoke, "child", child):
                probe.run(root, sender, editor, 1, persist=True)
            self.assertEqual(events[-1], "exit4")
            probe.verify(root, sender, editor, persist=True)
            for name in (probe.LEVEL, "offline.json"):
                path = root / name
                original = path.read_bytes()
                path.write_bytes(original + b" ")
                with self.subTest(name=name), self.assertRaisesRegex(ValueError, "changed"):
                    probe.verify(root, sender, editor, persist=True)
                probe.verify(root, sender, editor)
                path.write_bytes(original)
