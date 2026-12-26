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


class NativeComponentChecks(unittest.TestCase):
    def test_invalid_components_block_save_and_remain_offline_extras(self):
        observer = Path(__file__).with_name("Room126.inl").read_text(encoding="utf-8")
        read = observer.split("bool ReadLevel(", 1)[1].split("void SaveLevel(", 1)[0]
        for check in ("Component->GetOuter() == Actor", "!Component->HasAnyFlags(RF_Transient)",
                      "!SavedComponent(RootComponent)", "Components[0] != RootComponent",
                      "!SavedComponent(Lens)", "Lens->GetAttachParent() != RootComponent",
                      "Extras.Add(", "Durable = false", "&& (Offline || Durable)"):
            self.assertIn(check, read)
        self.assertIn("ReadLevel(Client) &&", observer)


def package(name):
    return f"/Game/Blendity/{name}.{name}"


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
        rows[owner].update(asset=f"/Engine/Transient.Mesh_{owner}", channels=1, sections=sections)
        for slot, (name, faces, color) in slots.items():
            corners = []
            for index, face in enumerate(faces):
                # Fan the two concave stair sides from their bottom back corner.
                if len(face) == 8:
                    pivot = (1, 6)[index]
                    face = face[pivot:] + face[:pivot]
                for i in range(1, len(face)-1):
                    corners.extend([list(face[0]), list(face[i+1]), list(face[i])])
            part = dict(name=name, slot=slot, binding="/Engine/Transient." + name.replace(" ", "_"),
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
        cameras = [dict(parent=i, actor=f"{100+i:032X}") for i in (40, 41)]
        self.final = dict(items=world(2), messages=52, cameras=cameras)
        self.proof = dict(run="trial", pid=4)
        self.report = dict(run="trial", pid=4, map="/Game/Room1312", connections=0,
                           messages=0, extras=[], background=[], cameras=deepcopy(cameras),
                           items=deepcopy(self.final["items"])[::-1])
        for row in self.report["items"]:
            if "asset" in row:
                row["asset"] = package(f"Mesh_{row['id']}")
            for part in row.get("sections", []):
                part["binding"] = package(part["name"].replace(" ", "_"))
                if part["pixels"] != "white":
                    part["BaseMapAsset"] = package(f"Albedo_{part['slot']}")
                if part["slot"] == 1:
                    part.update(NormalMapAsset=package("Normal"), ORMAsset=package("Packed"))
                del part["name"]  # Offline editor cannot read sender names.

        self.baked = dict(deepcopy(self.report), pid=1, messages=52, connections=2)

    def check(self, **changes):
        probe.check_offline(SOURCE, self.receipt, self.final, self.proof, dict(self.report, **changes), self.baked)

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

    def test_durable_camera_parts_are_exact(self):
        left, right = self.report["cameras"]
        for cameras in ([left], [left, left], [left, right, right], [left, dict(right, actor="C"*32)]):
            with self.assertRaisesRegex(ValueError, "camera"):
                self.check(cameras=cameras)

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

    def test_bake_must_match_final_live_session_and_owners(self):
        for changes in (dict(run="old"), dict(pid=4), dict(map="/Engine/Maps/Entry"),
                        dict(messages=51), dict(connections=1), dict(extras=["Preview"])):
            with self.subTest(changes=changes), patch.dict(self.baked, changes), self.assertRaises(ValueError):
                self.check()
        # Even identical save and reopen captures cannot legitimize a replacement actor.
        for capture in (self.baked, self.report):
            capture["items"][0]["actor"] = "F"*32
        with self.assertRaises(ValueError):
            self.check()

    def test_camera_parts_must_remain_unique_and_attached_to_their_live_owners(self):
        a, b = self.report["cameras"]
        for cameras in ([a, dict(b, actor=a["actor"])],
                        [dict(a, parent=b["parent"]), dict(b, parent=a["parent"])]):
            with self.subTest(cameras=cameras), self.assertRaises(ValueError):
                self.check(cameras=cameras)
        for capture in (self.baked, self.report):
            capture["cameras"][0]["actor"] = "E"*32
        with self.assertRaises(ValueError):
            self.check()

    def test_background_helper_cannot_hide_behind_an_existing_class(self):
        self.baked["background"] = ["Actor"]
        with self.assertRaises(ValueError):
            self.check(background=["Actor", "Actor"])
        self.baked["background"] = ["Actor:" + "A"*32]
        with self.assertRaises(ValueError):
            self.check(background=["Actor:" + "B"*32])

    def test_baked_mesh_material_and_texture_must_keep_their_packages(self):
        rows = self.report["items"]
        mesh = next(row for row in rows if row["id"] == 10)
        for target, key in [(mesh, "asset"), (section(rows, 2), "binding"),
                            (section(rows, 2), "BaseMapAsset"), (section(rows, 1), "NormalMapAsset"),
                            (section(rows, 1), "ORMAsset")]:
            with self.subTest(key=key), patch.dict(target, {key: package("Other")}), self.assertRaises(ValueError):
                self.check()

    def test_even_matching_captures_require_saved_recovered_texture(self):
        baked = section(self.baked["items"], 2)
        offline = section(self.report["items"], 2)
        for path in ("/Engine/Transient.Ceiling", "/Game/Other.Other",
                     "/Game/Blendity/../Old.Old", "/Game/Blendity/Old.New"):
            baked["BaseMapAsset"] = offline["BaseMapAsset"] = path
            with self.subTest(path=path), self.assertRaises(ValueError):
                self.check()

    def test_missing_or_empty_package_blocks_reopen(self):
        with TemporaryDirectory() as folder, patch.object(probe.smoke, "child") as child:
            root = Path(folder) / "trial"
            probe.stage(root)
            level = root / probe.LEVEL
            level.parent.mkdir(exist_ok=True)
            level.write_bytes(b"map")
            probe.smoke.publish(root / "2.json", self.final)
            probe.smoke.publish(root / "baked.json", self.baked)
            for name in probe.durable(SOURCE, self.final, self.baked).values():
                path = root / name
                path.parent.mkdir(exist_ok=True, parents=True)
                path.write_bytes(b"package")
            ceiling = root / probe.ASSETS / "Albedo_2.uasset"
            ceiling.unlink()
            for empty in (False, True):
                if empty:
                    ceiling.touch()
                with self.subTest(empty=empty), self.assertRaisesRegex(ValueError, "Albedo_2"):
                    probe.reopen(root, [], self.receipt)
                child.assert_not_called()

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

            def send(base, binary, index, receipt, frames, *, enable_identity=False):
                self.assertEqual(enable_identity, index == 0)
                if enable_identity:
                    (base / "sender/Assets/Scenes").mkdir()
                    marker = base / "sender" / probe.MARKER
                    marker.parent.mkdir()
                    marker.write_bytes(b"a" * 32)
                if index:
                    probe.smoke.publish(root / "baked.json", dict(self.baked, run=run))
                    for path in probe.durable(SOURCE, self.final, self.baked).values():
                        (root / path).parent.mkdir(exist_ok=True, parents=True)
                        (root / path).write_bytes(b"mock package")
                events.append(f"send{index}")
                request = dict(self.requests[index], run=run)
                receipt["connections"].append(request)
                for stage in ([0] if index == 0 else [1, 2]):
                    probe.smoke.publish(root / f"{stage}.json", dict(
                        pid=1, request=request, stage=stage, messages=50+stage, sync=1,
                        deletes=int(stage == 2), items=world(stage), extras=[],
                        environment=("B" if stage else "A")*32, cameras=self.final["cameras"]))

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
            for name in (probe.LEVEL, "offline.json", "baked.json", probe.ASSETS + "/Albedo_2.uasset"):
                path = root / name
                original = path.read_bytes()
                path.write_bytes(original + b" ")
                with self.subTest(name=name), self.assertRaisesRegex(ValueError, "changed"):
                    probe.verify(root, sender, editor, persist=True)
                probe.verify(root, sender, editor)
                path.write_bytes(original)
