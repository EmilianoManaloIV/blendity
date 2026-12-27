# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise the mesh evidence checker with synthetic captures."""
from collections import defaultdict
from copy import deepcopy
from itertools import product
import json
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
import unittest

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))
from tools.artist126.fidelity import mesh


RENDERERS = {
    "unity": ("built-in", "urp", "hdrp", "vrchat-compatible", "vrchat-absent",
              "vrchat-mismatched"),
    "unreal": ("static", "dynamic"),
    "godot": ("forward+", "mobile", "compatibility"),
    "blender": ("cycles", "eevee"),
}
SCENARIOS = (
    "ceiling-only", "wall-drag", "late-bake-after-undo", "moved-light",
    "editable-blockout", "baked-blockout", "joined-blockout", "ngons", "uv-seams",
    "holes", "split-normals", "mirrored-scale", "nonuniform-scale", "array-modifier",
    "curve-modifier", "instancing", "changed-topology",
)
PHASES = ("baseline", "edit", "save", "reconnect", "restart")
SCRIPT = ROOT / "tools" / "artist126" / "fidelity" / "mesh.py"


class MeshAcceptance(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.valid_capture = mesh.fixture()

    def setUp(self):
        self.capture = dict(self.valid_capture, rows=list(self.valid_capture["rows"]))

    def find_row(self, **criteria):
        return next(index for index, row in enumerate(self.capture["rows"])
                    if all(row[key] == value for key, value in criteria.items()))

    def edit_row(self, **criteria):
        index = self.find_row(**criteria)
        row = deepcopy(self.capture["rows"][index])
        self.capture["rows"][index] = row
        return row

    def rejects(self, message):
        with self.assertRaisesRegex(ValueError, message):
            mesh.check(self.capture)

    def test_every_receiver_renderer_scenario_and_persistence_phase_is_present(self):
        mesh.check(self.capture)
        expected = {
            (mode, engine, renderer, scenario)
            for engine, renderers in RENDERERS.items()
            for mode, renderer, scenario in product(("independent", "simultaneous"),
                                                    renderers, SCENARIOS)
        }
        actual = set()
        simultaneous_engines = defaultdict(set)
        for row in self.capture["rows"]:
            actual.add(tuple(row[key] for key in ("mode", "engine", "renderer", "scenario")))
            self.assertEqual(set(row["phases"]), set(PHASES))
            if row["mode"] == "simultaneous":
                simultaneous_engines[row["session"]].add(row["engine"])
        self.assertEqual(actual, expected)
        for engines in simultaneous_engines.values():
            self.assertEqual(engines, set(RENDERERS))

    def test_missing_or_duplicate_independent_route_is_rejected(self):
        index = self.find_row(mode="independent", engine="godot", renderer="mobile",
                              scenario="mirrored-scale")
        row = self.capture["rows"].pop(index)
        self.rejects("missing matrix rows")
        self.capture["rows"].insert(index, row)
        duplicate = deepcopy(row)
        duplicate["receiver_session"] += "-duplicate"
        duplicate["session"] += "-duplicate"
        self.capture["rows"].insert(index, duplicate)
        self.rejects("duplicate independent row")

    def test_world_geometry_is_shared_even_when_renderer_controls_agree_locally(self):
        row = self.edit_row(mode="simultaneous", engine="unity", scenario="wall-drag")
        for phase in row["phases"].values():
            for snapshot in phase.values():
                for triangle in snapshot["geometry"]:
                    for corner in triangle["corners"]:
                        corner["position"][0] += 30
        self.rejects("simultaneous world geometry")

    def test_one_pixel_cannot_represent_multiple_surfaces(self):
        row = self.edit_row(mode="independent", scenario="ceiling-only")
        for phase in row["phases"].values():
            for snapshot in phase.values():
                for sample in snapshot["pixels"]:
                    sample["xy"] = [0, 0]
        self.rejects("duplicate sample")

    def test_four_engines_must_share_the_same_simultaneous_run(self):
        row = self.edit_row(mode="simultaneous", engine="blender", scenario="wall-drag")
        row["session"] += "-split-off"
        self.rejects("simultaneous session needs all four engines")

    def test_simultaneous_receivers_must_report_the_same_source_revision_sequence(self):
        row = self.edit_row(mode="simultaneous", engine="unity", scenario="ceiling-only")
        for phase in row["phases"].values():
            for snapshot in phase.values():
                for key in ("revision", "frame_revision", "geometry_revision"):
                    snapshot[key] += 9
        self.rejects("same scenario and revisions")

    def test_cancelled_capture_without_restart_evidence_is_rejected(self):
        row = self.edit_row(mode="independent", engine="unreal", scenario="wall-drag")
        del row["phases"]["restart"]
        self.rejects("phases.*expected fields")

    def test_triangle_order_and_cyclic_corner_order_preserve_winding(self):
        row = self.edit_row(scenario="changed-topology")
        for phase in row["phases"].values():
            expected_geometry = phase["reference"]["geometry"]
            expected_geometry[0]["corners"][1]["normal"] = [0, 0.6, 0.8]
            observed_geometry = deepcopy(expected_geometry)
            observed_geometry[0]["corners"][1]["position"][0] += 0.00001
            observed_geometry.reverse()
            for triangle in observed_geometry:
                triangle["corners"] = triangle["corners"][1:] + triangle["corners"][:1]
            phase["observed"]["geometry"] = observed_geometry
        mesh.check(self.capture)

    def test_winding_corner_attributes_and_triangle_count_match_clean_import(self):
        phase = self.edit_row(scenario="ceiling-only")["phases"]["save"]
        geometry = phase["observed"]["geometry"]
        corners = geometry[0]["corners"]
        corners[1], corners[2] = corners[2], corners[1]
        self.rejects("oriented triangles")
        corners[1], corners[2] = corners[2], corners[1]
        corner = corners[1]
        for attribute in ("position", "normal", "uv0", "uv1"):
            with self.subTest(attribute=attribute):
                corner[attribute][0] += 0.125
                self.rejects("oriented triangles")
                corner[attribute][0] = phase["reference"]["geometry"][0]["corners"][1][attribute][0]
        geometry.append(deepcopy(geometry[0]))
        self.rejects("oriented triangles")

    def test_face_slot_and_material_ids_survive_restart(self):
        phase = self.edit_row(scenario="ceiling-only")["phases"]["restart"]
        triangle = phase["observed"]["geometry"][0]
        for key, value in (("face", "new-face"), ("slot", 50), ("material", "placeholder")):
            with self.subTest(key=key):
                original = triangle[key]
                triangle[key] = value
                self.rejects("face, slot or material identities differ")
                triangle[key] = original

    def test_live_source_hashes_and_final_revisions_are_exact_after_reconnect(self):
        phase = self.edit_row(scenario="ceiling-only")["phases"]["reconnect"]
        snapshot = phase["observed"]
        for key in ("frame_revision", "geometry_revision"):
            with self.subTest(key=key):
                snapshot[key] -= 1
                self.rejects("both be at the final revision")
                snapshot[key] = snapshot["revision"]
        original = snapshot["source_hashes"]
        snapshot["source_hashes"] = {"tiles": "a" * 64}
        self.rejects("source hashes changed")
        snapshot["source_hashes"] = original
        for item in phase.values():
            for key in ("revision", "frame_revision", "geometry_revision"):
                item[key] += 1
        self.rejects("must retain the final edit revision")

    def test_tolerances_cannot_hide_geometry_drift_on_restart(self):
        row = self.edit_row(scenario="ceiling-only")
        restart = row["phases"]["restart"]
        # Reference-to-reference and restart reference-to-receiver each differ by
        # 0.00004. The receiver itself drifts by 0.00008 from the displayed edit.
        restart["reference"]["geometry"][0]["corners"][0]["position"][0] += 0.00004
        restart["observed"]["geometry"][0]["corners"][0]["position"][0] += 0.00008
        self.rejects("oriented triangles")

    def test_pixels_match_by_location_including_alpha_and_flat_control(self):
        phase = self.edit_row(scenario="ceiling-only")["phases"]["edit"]
        sample = phase["observed"]["pixels"][0]
        sample["xy"][0] += 1
        self.rejects("displayed sample locations differ")
        sample["xy"][0] -= 1
        sample["rgba"][3] -= 1
        self.rejects("RGBA or flat control differs")
        sample["rgba"][3] += 1
        sample["flat"][3] -= 1
        self.rejects("RGBA or flat control differs")
        sample["flat"] = sample["rgba"][:]
        self.rejects("distinct from flat control")

    def test_unedited_wall_and_floor_materials_and_ceiling_pixels_are_checked(self):
        row = self.edit_row(scenario="ceiling-only")
        for phase in PHASES[1:]:
            for snapshot in row["phases"][phase].values():
                wall = next(triangle for triangle in snapshot["geometry"]
                            if triangle["surface"] == "wall")
                wall["material"] = "wrong-wall-material"
        self.rejects("face, slot or material identities differ")
        for phase in PHASES[1:]:
            for side, snapshot in row["phases"][phase].items():
                wall = next(triangle for triangle in snapshot["geometry"]
                            if triangle["surface"] == "wall")
                wall["material"] = next(triangle["material"]
                                        for triangle in row["phases"]["baseline"][side]["geometry"]
                                        if triangle["surface"] == "wall")
                snapshot["pixels"] = deepcopy(row["phases"]["baseline"][side]["pixels"])
        self.rejects("ceiling edit must change ceiling pixels only")

    def test_wall_drag_requires_changed_wall_shape_and_preserved_bindings(self):
        row = self.edit_row(scenario="wall-drag")
        for phase in PHASES[1:]:
            for side, snapshot in row["phases"][phase].items():
                snapshot["geometry"] = deepcopy(row["phases"]["baseline"][side]["geometry"])
        self.rejects("wall did not move")

    def test_old_bake_arriving_after_undo_keeps_the_last_working_frame(self):
        row = self.edit_row(scenario="late-bake-after-undo")
        row["late_bake"]["arrived_after_undo"] = False
        self.rejects("missing rejected bake")
        row["late_bake"]["arrived_after_undo"] = True
        for phase in PHASES[1:]:
            for snapshot in row["phases"][phase].values():
                snapshot["pixels"][0]["rgba"][0] += 5
        self.rejects("Undo did not restore displayed pixels")

    def test_moved_light_rejects_pixels_unchanged_from_original_lighting(self):
        row = self.edit_row(scenario="moved-light")
        for phase in PHASES[1:]:
            for side, snapshot in row["phases"][phase].items():
                snapshot["pixels"] = deepcopy(row["phases"]["baseline"][side]["pixels"])
        self.rejects("moved light must change the lighting and displayed pixels")

    def test_changed_topology_requires_a_different_triangle_count(self):
        row = self.edit_row(scenario="changed-topology")
        for phase in PHASES[1:]:
            for side, snapshot in row["phases"][phase].items():
                snapshot["geometry"] = deepcopy(row["phases"]["baseline"][side]["geometry"])
        self.rejects("topology fixture must change triangle count")

    def test_nonfinite_corner_attributes_are_rejected(self):
        phase = self.edit_row(scenario="ceiling-only")["phases"]["edit"]
        for value in (float("nan"), float("inf")):
            with self.subTest(value=value):
                phase["observed"]["geometry"][0]["corners"][0]["uv1"][0] = value
                self.rejects("invalid position, split normal or corner UV")

    def test_editable_room_uses_original_faces_slots_and_ceiling_mapping(self):
        row = self.edit_row(scenario="editable-blockout")
        slots = [3] * 6 + [0, 2] + [1] * 4 + [4] * 10
        for phase in row["phases"].values():
            for snapshot in phase.values():
                counts = defaultdict(int)
                ceiling = set()
                for triangle in snapshot["geometry"]:
                    face = triangle["face"]
                    counts[face] += 1
                    slot = slots[int(face)]
                    self.assertEqual((triangle["object"], triangle["slot"], triangle["material"]),
                                     ("10", slot, str(slot)))
                    if face == "7":
                        for corner in triangle["corners"]:
                            x, y, z = corner["position"]
                            ceiling.add((x, y, z))
                            self.assertEqual(corner["uv0"], [-x, z])
                self.assertEqual(counts, {str(i): 6 if i in (12, 13) else 2 for i in range(22)})
                self.assertEqual(ceiling, set(product((-4, 4), (3.5,), (-3, 3))))

    def test_each_phase_checks_clean_and_received_uvs_independently(self):
        row = self.edit_row(scenario="editable-blockout")
        for name, phase in row["phases"].items():
            for side, snapshot in phase.items():
                with self.subTest(phase=name, side=side):
                    triangle = next(t for t in snapshot["geometry"] if t["face"] == "12")
                    uv = triangle["corners"][0]["uv0"]
                    original = uv[0]
                    uv[0] += 0.00006
                    with self.assertRaisesRegex(ValueError, f"{name}.{side}: .*face 12: source UV0"):
                        mesh.check_row(row, self.capture["source_hashes"], "room")
                    uv[0] = original

    def test_agreeing_exports_cannot_hide_wrong_ceiling_bindings_or_uvs(self):
        original = self.edit_row(scenario="editable-blockout", mode="independent")
        for fault in ("material", "slot", "sign", "scale", "constant", "paint-and-zero"):
            with self.subTest(fault=fault):
                row = deepcopy(original)
                for phase in row["phases"].values():
                    for snapshot in phase.values():
                        for triangle in snapshot["geometry"]:
                            if triangle["face"] != "7":
                                continue
                            if fault in ("material", "paint-and-zero"):
                                triangle["material"] = "wall-paint"
                            if fault == "slot":
                                triangle["slot"] = 5
                            for corner in triangle["corners"]:
                                u, v = corner["uv0"]
                                if fault == "sign":
                                    corner["uv0"] = [-u, v]
                                elif fault == "scale":
                                    corner["uv0"] = [u, v * 2]
                                elif fault in ("constant", "paint-and-zero"):
                                    corner["uv0"] = [0, 0]
                with self.assertRaisesRegex(ValueError, "editable room 10"):
                    mesh.check_row(row, self.capture["source_hashes"], "room")

    def test_simultaneous_receivers_cannot_agree_on_missing_stair_profile(self):
        session = self.edit_row(scenario="editable-blockout", mode="simultaneous")["session"]
        for index, row in enumerate(self.capture["rows"]):
            if row["session"] != session:
                continue
            row = deepcopy(row)
            self.capture["rows"][index] = row
            for phase in row["phases"].values():
                for snapshot in phase.values():
                    snapshot["geometry"] = [t for t in snapshot["geometry"] if t["face"] != "13"]
        self.rejects("simultaneous/.*editable room 10 source face")

    def test_matching_corrupt_geometry_cannot_replace_a_source_face(self):
        original = self.edit_row(scenario="editable-blockout", mode="independent")
        for fault in ("displaced", "relabeled", "duplicated", "collapsed", "reversed"):
            with self.subTest(fault=fault):
                row = deepcopy(original)
                for phase in row["phases"].values():
                    for snapshot in phase.values():
                        faces = [t for t in snapshot["geometry"] if t["face"] == "8"]
                        corners = faces[0]["corners"]
                        if fault == "displaced":
                            corners[0]["position"][1] += 0.25
                        elif fault == "relabeled":
                            for triangle in faces:
                                triangle["face"] = "08"
                        elif fault == "duplicated":
                            faces[1]["corners"] = deepcopy(corners)
                        elif fault == "collapsed":
                            corners[1] = deepcopy(corners[0])
                        else:
                            corners.reverse()
                with self.assertRaisesRegex(ValueError, "editable room 10"):
                    mesh.check_row(row, self.capture["source_hashes"], "room")

    def test_equivalent_stair_and_ceiling_diagonals_preserve_corner_attributes(self):
        row = self.edit_row(scenario="editable-blockout", mode="independent")
        for phase in row["phases"].values():
            for snapshot in phase.values():
                for face, diagonal in (("7", {(-4, -3), (4, 3)}),
                                       ("12", {(-1.5, 0), (-0.5, 0.5)})):
                    pair = [t for t in snapshot["geometry"] if t["face"] == face
                            and diagonal <= {tuple(c["uv0"]) for c in t["corners"]}]
                    first, second = pair
                    # Rotate around the unshared corner b, then flip the diagonal.
                    corners = first["corners"]
                    b = next(i for i, corner in enumerate(corners)
                             if tuple(corner["uv0"]) not in diagonal)
                    d = next(corner for corner in second["corners"]
                             if tuple(corner["uv0"]) not in diagonal)
                    first["corners"] = [corners[b - 1], corners[b], d]
                    second["corners"] = [corners[b], corners[(b + 1) % 3], d]
                    if snapshot is phase["observed"]:
                        second["corners"] = second["corners"][1:] + second["corners"][:1]
                snapshot["geometry"].reverse()
        mesh.check(self.capture)

    def test_noise_does_not_validate_collinear_stair_corners(self):
        row = self.edit_row(scenario="editable-blockout")
        for phase in row["phases"].values():
            for snapshot in phase.values():
                stairs = [t for t in snapshot["geometry"] if t["face"] == "12"]
                a, b, g = stairs[0]["corners"]
                d = stairs[3]["corners"][1]
                stairs[0]["corners"] = [a, b, d]
                stairs[3]["corners"] = [a, d, g]
                g["position"][1] += 0.000001
        with self.assertRaisesRegex(ValueError, "face 12: collapsed"):
            mesh.check_row(row, self.capture["source_hashes"], "room")

    def test_editable_material_edit_cannot_be_a_revision_only(self):
        row = self.edit_row(scenario="editable-blockout")
        for phase in row["phases"].values():
            for side, snapshot in phase.items():
                snapshot["pixels"] = deepcopy(row["phases"]["baseline"][side]["pixels"])
        with self.assertRaisesRegex(ValueError, "visible change"):
            mesh.check_row(row, self.capture["source_hashes"], "room")

    def test_untextured_geometry_can_keep_constant_uv0(self):
        row = self.edit_row(scenario="baked-blockout", mode="independent", engine="unreal")
        for phase in row["phases"].values():
            for snapshot in phase.values():
                for triangle in snapshot["geometry"]:
                    for corner in triangle["corners"]:
                        corner["uv0"] = [0, 0]
        mesh.check(self.capture)

    def test_cli_checks_read_only_evidence_and_requires_native_candidate(self):
        with TemporaryDirectory() as folder:
            path = Path(folder) / "capture.json"
            content = json.dumps(self.capture).encode("utf-8")
            path.write_bytes(content)

            def run(*args):
                result = subprocess.run([sys.executable, "-B", str(SCRIPT), *args, str(path)],
                                        capture_output=True, text=True, check=False)
                return result.returncode, result.stdout, result.stderr

            code, out, error = run()
            self.assertEqual(code, 0, error)
            self.assertIn("synthetic capture passed", out)
            self.assertEqual(path.read_bytes(), content)
            code, _, error = run("--candidate", self.capture["candidate"])
            self.assertNotEqual(code, 0)
            self.assertIn("expected native evidence", error)
            self.assertEqual(path.read_bytes(), content)
            malformed = content.replace(b'"version": 1', b'"version": 1, "version": 1', 1)
            path.write_bytes(malformed)
            code, _, error = run()
            self.assertNotEqual(code, 0)
            self.assertIn("duplicate JSON field", error)
            self.assertEqual(path.read_bytes(), malformed)
