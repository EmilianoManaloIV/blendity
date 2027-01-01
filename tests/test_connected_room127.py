# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline controls only. The native trial needs a Hub slot and a joined build."""

import copy
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools/verification"))
import connected_room127 as trial
import room127


def capture(mesh):
    points, triangles = [], []
    for face in mesh.faces:
        base = len(points) // 3
        points.extend(v for i in face for v in mesh.vertices[i])
        # Explicit ear cuts for C5's two concave stair ends.
        if len(face) == 8:
            cuts = [(1, 2, 3), (1, 3, 4), (1, 4, 5), (1, 5, 6), (1, 6, 7), (1, 7, 0)]
            if face[0] == 15:
                cuts = [(7-c, 7-b, 7-a) for a, b, c in cuts]
        else:
            cuts = [(0, 1, 2), (0, 2, 3)]
        triangles.extend(base+i for tri in cuts for i in tri)
    return dict(vertices=len(points)//3, points=points, triangles=triangles,
                uv=[v for pair in mesh.uvs() for v in pair])


class ConnectedRoom(unittest.TestCase):
    def setUp(self):
        import json
        self.room = json.loads(room127.fixture()["room.json"])
        rows = []
        for obj in self.room["objects"]:
            material = self.room["materials"][obj["material"]]
            rows.append(dict(id=obj["id"], name=obj["name"], position=obj["position"],
                             rotation=obj["rotation"], scale=obj["scale"], box=obj["collider"] or [],
                             instance=str(obj["id"]), mesh=str(obj["mesh"] + 1), guid="asset" + str(obj["mesh"]),
                             material=Path(material["path"]).stem, binding=material["path"],
                             width=3, **capture(room127.geometry()[obj["mesh"]])))
        self.reports = [dict(run="trial", pid=42, stage=i, opened=2, items=copy.deepcopy(rows)) for i in range(2)]
        for row in self.reports[1]["items"][:6]:
            row["width"] = 4
            row["box"] = [4, 3, 0.2]
            row["points"][::3] = [x*4/3 for x in row["points"][::3]]

    def check(self):
        trial.validate(self.room, self.reports, "trial", 42)

    def test_surface_mapping_needs_area_in_both_stages(self):
        for report in self.reports:
            report["items"][0]["uv"] = [0, 0, 1, 1, 2, 2]
        with self.assertRaises(ValueError):
            self.check()

    def test_shared_sources_survive_edit(self):
        self.check()

    def test_each_wall_requires_its_stage_specific_fit(self):
        for stage, report in enumerate(self.reports):
            for row in report["items"][:6]:
                original = row["box"]
                for bad in ([4-stage, 3, 0.2], [], None):
                    with self.subTest(stage=stage, wall=row["id"], box=bad):
                        if bad is None:
                            del row["box"]
                        else:
                            row["box"] = bad
                        with self.assertRaisesRegex(ValueError, f"collider {row['id']}"):
                            self.check()
                        row["box"] = original

    def test_wall_refit_preserves_exact_height_and_depth(self):
        for axis in (1, 2):
            row = self.reports[1]["items"][5]
            original = row["box"][axis]
            row["box"][axis] += 1e-6  # Within the fixture tolerance, but changed across captures.
            with self.subTest(axis=axis), self.assertRaisesRegex(ValueError, "changed binding 15"):
                self.check()
            row["box"][axis] = original

    def test_partial_collapse_on_every_wall_is_rejected(self):
        for report in self.reports:
            for wall in report["items"][:6]:
                wall["uv"][8:16] = [0, 0] * 4
        with self.assertRaises(ValueError):
            self.check()

    def test_complete_but_wrong_initial_projection_is_rejected(self):
        for report in self.reports:
            item = report["items"][-1]
            item["uv"][1::2] = [1-v for v in item["uv"][1::2]]
        with self.assertRaises(ValueError):
            self.check()

    def test_reindexed_vertices_and_reversed_winding_are_valid(self):
        for report in self.reports:
            for item in report["items"]:
                for key, stride in (("points", 3), ("uv", 2)):
                    data = item[key]
                    item[key] = [v for i in reversed(range(0, len(data), stride)) for v in data[i:i+stride]]
                item["triangles"] = [item["vertices"]-1-i for i in reversed(item["triangles"])]
        self.check()

    def test_duplicate_triangle_cannot_replace_equal_area_neighbor(self):
        for report in self.reports:
            triangles = report["items"][-2]["triangles"]
            triangles[:3] = triangles[3:6]
        with self.assertRaises(ValueError):
            self.check()

    def test_same_mesh_identity_cannot_report_different_indices(self):
        for report in self.reports:
            report["items"][1]["triangles"].reverse()
        with self.assertRaises(ValueError):
            self.check()

    def test_material_and_placement_aliases_are_rejected(self):
        for field in ("binding", "instance"):
            reports = copy.deepcopy(self.reports)
            for report in reports:
                item = report["items"][-1]
                item[field] = item["mesh"]
            with self.subTest(field=field), self.assertRaises(ValueError):
                trial.validate(self.room, reports, "trial", 42)

    def test_reject_each_drift(self):
        for field, value in dict(instance="99", mesh="split", guid="copy", width=3, name="Old",
                                 binding="other", material="other", position=[0, 0, 0], rotation=[0]*4,
                                 scale=[0]*3, box=[], uv=[0, 0, 1, 0, 1, 1]).items():
            with self.subTest(field=field), self.assertRaises(ValueError):
                row = self.reports[1]["items"][2]
                old = row[field]
                row[field] = value
                try:
                    self.check()
                finally:
                    row[field] = old

    def test_reject_stale_or_incomplete(self):
        for change in (dict(run="old"), dict(pid=1), dict(stage=0), dict(opened=1),
                       dict(items=self.reports[1]["items"][:-1]),
                       dict(items=self.reports[1]["items"]*2)):
            with self.subTest(field=next(iter(change))), self.assertRaises(ValueError):
                trial.validate(self.room, [self.reports[0], dict(self.reports[1], **change)], "trial", 42)

    def test_prepare_copies_only_to_scratch_and_rejects_reuse(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory).resolve() / "trial"
            room, env = trial.prepare(root)
            self.assertEqual(room127.verify(root / "source"), room)
            self.assertEqual(room127.verify(root / "project"), room)
            self.assertEqual(Path(env["BLENDITY_PROJECT"]), root / "project")
            package = root / "host/unity/Packages" / trial.smoke.BRIDGE.name
            self.assertEqual((package / "Editor" / trial.PROBE.name).read_bytes(), trial.PROBE.read_bytes())
            with self.assertRaises(FileExistsError):
                trial.prepare(root)
            self.assertEqual(room127.verify(root / "source"), room)

    def test_receipt_uses_staged_code_even_if_checkout_advances(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / "checkout/bridge"
            package = root / "host/unity/Packages/bridge"
            probe = root / "checkout/ConnectedRoom.cs"
            name = "Editor/SurfaceProfiles.cs"
            for folder in (source, package):
                (folder / "Editor").mkdir(parents=True)
                (folder / name).write_bytes(b"before")
            probe.write_bytes(b"original probe")
            with patch.object(trial.smoke, "BRIDGE", source), patch.object(trial, "PROBE", probe):
                pins = trial.pin_package(package)
                (source / name).write_bytes(b"after")
                probe.write_bytes(b"next probe")
                staged = package / "Editor" / probe.name
                staged.with_suffix(".cs.meta").write_bytes(b"generated by Unity")
                trial.publish_receipt(root, pins, run="offline")
                receipt = trial.read(root / "receipt.json")
                self.assertEqual(receipt["bridge"], {name: trial.digest(package / name)})
                self.assertEqual(receipt["probe"], trial.digest(staged))
                self.assertNotEqual(receipt["bridge"], trial.hashes(source))
                self.assertNotEqual(receipt["probe"], trial.digest(probe))

    def test_changed_staged_code_prevents_receipt(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory).resolve() / "trial"
            pins = {}
            trial.prepare(root, pins=pins)
            package = root / "host/unity/Packages" / trial.smoke.BRIDGE.name
            for name in ("SurfaceProfiles.cs", "SurfaceProfiles.cs.meta", trial.PROBE.name, "Extra.cs"):
                path = package / "Editor" / name
                before = path.read_bytes() if path.exists() else None
                with self.subTest(name=name):
                    path.write_bytes(b"changed")
                    with self.assertRaisesRegex(ValueError, "staged .* changed"):
                        trial.publish_receipt(root, pins)
                    self.assertFalse((root / "receipt.json").exists())
                    if before is None:
                        path.unlink()
                    else:
                        path.write_bytes(before)

    def test_existing_directory_and_project_refused(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory).resolve()
            with self.assertRaises((ValueError, FileExistsError)):
                trial.prepare(root)
            (root / "Assets").mkdir()
            with self.assertRaises(ValueError):
                trial.prepare(root / "child")
            self.assertFalse((root / "child").exists())


    def test_consistently_collapsed_uvs_do_not_prove_mapping_survived(self):
        # A constant pair still contains two different scalar values.
        for report in self.reports:
            for row in report["items"]:
                row["uv"] = [0, 1] * row["vertices"]
        with self.assertRaises(ValueError):
            self.check()

    def test_consistent_alias_between_unrelated_meshes_is_rejected(self):
        for report in self.reports:
            for row in report["items"]:
                row["mesh"] = "1"
        with self.assertRaises(ValueError):
            self.check()


if __name__ == "__main__":
    unittest.main()
