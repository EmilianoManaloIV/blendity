# SPDX-License-Identifier: GPL-2.0-or-later
"""Synthetic adapter contract controls. These tests never start an editor."""

from copy import deepcopy
from importlib.util import module_from_spec, spec_from_file_location
import hashlib
import json
from math import hypot
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest


REPO = Path(__file__).resolve().parents[3]
SPEC = spec_from_file_location(
    "godot1376_adapter", REPO / "tools/artist126/hub/four/godot1376/adapter.py"
)
adapter = module_from_spec(SPEC)
SPEC.loader.exec_module(adapter)
RUN = "ac1376"
PORT = 39176
SENDER = 500
PHASES = ("initial", "changed", "reconnect", "deleted", "saved", "reopened", "clean")


def write(path, data):
    path.write_text(json.dumps(data), encoding="utf-8")


def read(path):
    return json.loads(path.read_text(encoding="utf-8"))


def native_surfaces(manifest, fixture, owner, deleted):
    room = fixture.ramp_mesh() if owner == "30" else fixture.room_mesh("test")
    mesh = manifest["meshes"][{"10": "0", "20": "1", "30": "2"}[owner]]
    surfaces = {}
    for face, slot in zip(room.faces, room.slots):
        if owner == "10" and deleted and slot == 4:
            continue
        if slot not in surfaces:
            material = manifest["materials"][str(mesh["material_ids"][slot])]
            textures = {}
            for field, map_name in (("base", "Base_Map"), ("normal", "Normal_Map"), ("rough", "Roughness_Map")):
                source = manifest["images"].get(material["maps"].get(map_name))
                textures[field] = {}
                if source:
                    rgb = source["pixels_rgb"]
                    pixels = bytes(channel for row in rgb for pixel in row for channel in (*pixel, 255))
                    textures[field] = dict(width=len(rgb[0]), height=len(rgb), rgba=pixels.hex())
            surfaces[slot] = dict(slot=slot, name=material["name"], positions=[], normals=[], indices=[], uv=[],
                                  **textures)
        surface = surfaces[slot]
        points = [room.vertices[index] for index in face]
        # The concave stair end admits a fan from its tall-side bottom corner.
        if len(points) == 8:
            pivot = next(i for i, (_, y, z) in enumerate(points) if y == 0 and z == 1.5)
            points = points[pivot:] + points[:pivot]
        start = len(surface["positions"])
        surface["positions"].extend([[-x, y, z] for x, y, z in points])
        cross = fixture.cross
        normal = tuple(sum(axis) for axis in zip(*(cross(a, b) for a, b in zip(points, points[1:] + points[:1]))))
        nx, ny, nz = normal
        length = hypot(*normal)
        surface["normals"].extend([[-nx/length, ny/length, nz/length]] * len(points))
        surface["uv"].extend([[u, 1-v] for u, v in fixture.face_uvs(points)])
        for i in range(1, len(points)-1):
            surface["indices"].extend([start, start+i, start+i+1])
    for surface in surfaces.values():
        surface["uv"] = [surface["uv"], len(surface["uv"]), True]
        surface["uv2"] = [[], 0, True]
    return sorted(surfaces.values(), key=lambda surface: surface["slot"])


def node_rows(prefix, scene, deleted):
    parents = {10: 0, 11: 10, 12: 10, 20: 0, 21: 20, 22: 21, 23: 21, 30: 0, 40: 0, 41: 0}
    if deleted:
        del parents[12]
    root = prefix + "0"
    rows = [dict(instance=root, parent=scene, id=0, name="Blendity Live Link", kind="Node3D", owned=True, pair={})]
    links = {}
    for key, parent in parents.items():
        links[str(key)] = prefix + str(key)
        rows.append(dict(instance=links[str(key)], parent=prefix + str(parent), id=key, name=str(key),
                         kind="MeshInstance3D" if key in (10, 20, 30) else "Node3D", owned=True, pair={}))
        if key == 12:
            rows.append(dict(instance=prefix + "helper", parent=links["12"], id=0, name="Stair Helper",
                             kind="Node3D", owned=True, pair={}))
    return root, links, rows


class Scratch(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()
        self.live = self.root / "live"
        self.clean = self.root / "clean"
        self.live.mkdir()
        self.clean.mkdir()
        self.exe = self.root / "godot"
        self.prefs = self.root / "trust"

    def launch(self, root, mode, run=RUN):
        return adapter.launch(root, mode, self.exe, self.prefs, run)


class Staging(Scratch):
    def test_fresh_project_and_isolated_profile(self):
        for root, mode in ((self.live, "live"), (self.clean, "clean")):
            argv, cwd, env = self.launch(root, mode)
            self.assertEqual(Path(argv[0]), self.exe)
            self.assertIn("--editor", argv)
            self.assertEqual(cwd, root / "godot")
            self.assertTrue((cwd / "trial.tscn").is_file())
            self.assertTrue((cwd / "addons/room/observer.gd").is_file())
            self.assertTrue((cwd / "addons/blendity_livelink/link_client.gd").is_file())
            self.assertTrue((root / "profile").is_dir())
            self.assertEqual(Path(env["ROOM126_DIR"]), root)
            self.assertEqual(Path(env["BLENDITY_PREFS_DIR"]), self.prefs)
            self.assertEqual(env["ROOM126_TOKEN"], RUN)
            self.assertEqual(env["ROOM126_MODE"], mode)
            with self.assertRaisesRegex(ValueError, "fresh"):
                self.launch(root, mode)

    def test_project_ancestor_rejected_before_staging(self):
        marker = self.root / "project.godot"
        marker.touch()
        with self.assertRaisesRegex(ValueError, "ancestor"):
            self.launch(self.live, "live")
        self.assertEqual(list(self.live.iterdir()), [])

    def test_reopen_reuses_saved_scene_and_rejects_drift(self):
        _, project, _ = self.launch(self.live, "live")
        scene = project / "trial.tscn"
        with self.assertRaises((FileNotFoundError, ValueError)):
            self.launch(self.live, "offline")
        scene.write_text("synthetic saved scene", encoding="utf-8")
        write(self.live / "saved.result.json", dict(saved=hashlib.sha256(scene.read_bytes()).hexdigest()))
        settings = project / "project.godot"
        original = settings.read_text(encoding="utf-8")
        rewritten = "; Engine configuration file.\n; Edit using the Godot editor.\n\n"
        rewritten += original.replace("\n[", "\n\n[")
        settings.write_text(rewritten, encoding="utf-8")
        self.assertEqual(self.launch(self.live, "offline")[1], project)
        self.assertEqual(scene.read_text(encoding="utf-8"), "synthetic saved scene")
        settings.write_text(rewritten.replace("gl_compatibility", "mobile"), encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "probe drift"):
            self.launch(self.live, "offline")
        settings.write_text(rewritten, encoding="utf-8")
        scene.write_text("drift", encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "save changed"):
            self.launch(self.live, "offline")


class Observations(Scratch):
    def setUp(self):
        super().setUp()
        self.launch(self.live, "live")
        self.launch(self.clean, "clean")
        fixture = adapter.fixture
        original = read(REPO / "examples/artist126/room/room.json")
        changed = deepcopy(original)
        changed_path = "Assets/room/changed/albedo.png"
        image = changed["images"].pop(fixture.CEILING_MAP)
        image["pixels_rgb"] = [[[255-c for c in pixel] for pixel in row] for row in image["pixels_rgb"]]
        changed["images"][changed_path] = image
        changed["materials"]["2"]["maps"]["Base_Map"] = changed_path
        (self.root / "source").mkdir()
        write(self.root / "source/room.json", original)
        write(self.root / "changed.json", changed)
        self.rows = {}
        for phase in PHASES:
            root = self.phase_root(phase)
            pid = 503 if phase == "clean" else 502 if phase == "reopened" else 501
            mode = {"clean": "clean", "reopened": "offline"}.get(phase, "live")
            write(root / f"{mode}.ready", dict(run=RUN, pid=pid, version="4.7.2-stable (official)"))
            request = dict(run=RUN, phase=phase, port=PORT, sender=SENDER)
            scene = "scene-live"
            prefix = "prior-" if phase in ("initial", "changed") else "next-"
            if mode != "live":
                scene = f"scene-{mode}"
                prefix = f"{mode}-"
            if mode == "offline":
                request.update(port=0, sender=0)
            deleted = phase in ("deleted", "saved", "reopened", "clean")
            root_id, links, nodes = node_rows(prefix, scene, deleted)
            family = [] if mode != "live" else ["prior-12", "prior-helper"]
            if mode == "live" and prefix == "next-":
                family += ["next-12", "next-helper"]
            meshes = {owner: native_surfaces(original if phase == "initial" else changed, fixture, owner, deleted)
                      for owner in ("10", "20", "30")}
            if mode == "offline":
                for surfaces in meshes.values():
                    for surface in surfaces:
                        surface["uv"] = surface["uv"][0]
                        surface["uv2"] = surface["uv2"][0]
            record = dict(run=RUN, phase=phase, pid=pid, editor=True, offline=mode == "offline",
                          scene=scene, root=root_id, title="room", port=request["port"], request=request,
                          binding=dict(peer="peer", session=prefix, scene="linked-room"), stage=2 if deleted else 1,
                          counts=dict(sync=1, sync_end=1, mesh=3, delete=int(phase in ("deleted", "saved"))),
                          commits=1, family=family, remaining=[] if deleted else family,
                          links=links, nodes=nodes, meshes=meshes)
            if phase in ("saved", "reopened"):
                record["saved"] = hashlib.sha256((self.live / "godot/trial.tscn").read_bytes()).hexdigest()
            write(root / f"{phase}.request.json", request)
            self.rows[phase] = record
            write(self.result_path(phase), record)

    def phase_root(self, phase):
        return self.clean if phase == "clean" else self.live

    def result_path(self, phase):
        return self.phase_root(phase) / f"{phase}.result.json"

    def verify(self):
        return adapter.verify(self.live, self.clean, RUN)

    def reject(self, phase, message, change):
        report = deepcopy(self.rows[phase])
        path = self.result_path(phase)
        change(report)
        write(path, report)
        try:
            with self.assertRaisesRegex(ValueError, message):
                self.verify()
        finally:
            write(path, self.rows[phase])

    def test_complete_native_reports_accept_new_instance_ids(self):
        self.assertTrue(self.verify())

    def test_rejects_foreign_or_missing_phase_evidence(self):
        for case in (dict(run="deed"), dict(phase="changed"), dict(pid=700), dict(port=PORT+1)):
            with self.subTest(case=case):
                self.reject("deleted", "foreign observation|wrong sender", lambda report: report.update(case))
        self.result_path("reconnect").unlink()
        with self.assertRaises(FileNotFoundError):
            self.verify()

    def test_rejects_other_editor_versions(self):
        ready = self.live / "live.ready"
        for version in ("4.7.1-stable (official)", "4.7.20-stable (official)", "4.7.2-dev (local)"):
            with self.subTest(version=version):
                write(ready, dict(read(ready), version=version))
                with self.assertRaisesRegex(ValueError, "wrong editor"):
                    self.verify()

    def test_rejects_offline_editor_process_reuse(self):
        ready = self.live / "offline.ready"
        write(ready, dict(read(ready), pid=501))
        self.reject("reopened", "editor process reuse", lambda report: report.update(pid=501))

    def test_rejects_clean_import_from_a_different_sender(self):
        request = dict(self.rows["clean"]["request"], sender=SENDER+1)
        write(self.clean / "clean.request.json", request)
        self.reject("clean", "wrong clean sender", lambda report: report.update(request=request))

    def test_rejects_old_texture_and_transient_helper(self):
        original = next(surface["base"] for surface in self.rows["initial"]["meshes"]["20"] if surface["slot"] == 2)

        def stale_ceiling(report):
            next(surface for surface in report["meshes"]["20"] if surface["slot"] == 2)["base"] = original

        self.reject("changed", "wrong base pixels|wrong ceiling region", stale_ceiling)
        self.reject("deleted", "surviving stair family",
                    lambda report: report["nodes"].append(dict(
                        instance="next-helper", parent=report["links"]["10"], id=0, name="Stair Helper",
                        kind="Node3D", owned=True, pair={})))

    def test_rejects_unaffected_native_surface_drift(self):
        def move_uv(report):
            report["meshes"]["20"][0]["uv"][0][0][0] += 0.125

        self.reject("deleted", "surviving surface changed", move_uv)
        self.reject("clean", "save or clean import differs", move_uv)
        self.reject("reopened", "saved surfaces changed",
                    lambda report: report["meshes"]["30"][0]["uv"][0].__setitem__(0, 999))

    def test_rejects_invalid_native_normals(self):
        self.reject("changed", "invalid normals",
                    lambda report: report["meshes"]["30"][0]["normals"].__setitem__(0, [0, 0, 0]))

    def test_rejects_probe_drift(self):
        path = self.clean / "godot/addons/room/observer.gd"
        path.write_bytes(path.read_bytes() + b"\n")
        with self.assertRaisesRegex(ValueError, "probe drift"):
            self.verify()


if __name__ == "__main__":
    unittest.main()
