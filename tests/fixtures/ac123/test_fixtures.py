# SPDX-License-Identifier: GPL-2.0-or-later
"""Acceptance checks of generated 0933 files, using independent geometric queries."""

import hashlib
import json
import math
from collections import Counter
from copy import deepcopy
from fractions import Fraction
from pathlib import Path
import re
from runpy import run_path
import subprocess
import sys
from tempfile import TemporaryDirectory
import unittest


TOOL = Path(__file__).resolve().parents[3] / "tools/ac123/fixtures.py"
FILES = {"manifest.json", "meshes.json", "expectations.json"}
RAY = (1, math.sqrt(2), math.sqrt(3))


def minus(left, right):
    return tuple(a - b for a, b in zip(left, right))


def dot(left, right):
    return sum(a * b for a, b in zip(left, right))


def cross(left, right):
    a, b, c = left
    d, e, f = right
    return (b * f - c * e, c * d - a * f, a * e - b * d)


def vertices_mm(mesh):
    scale = Fraction(*mesh.get("scale", [1, 1]))
    if scale == 1:
        return mesh["vertices"]
    return [tuple(value * scale for value in point) for point in mesh["vertices"]]


def ray_hits(mesh, point, direction=RAY):
    """Return positive ray distances to distinct surfaces, including coplanar seams."""
    vertices = vertices_mm(mesh)
    hits = []
    for i, j, k in mesh["triangles"]:
        a, b, c = vertices[i], vertices[j], vertices[k]
        edge_b = minus(b, a)
        edge_c = minus(c, a)
        perp = cross(direction, edge_c)
        det = dot(edge_b, perp)
        if abs(det) < 1e-9:
            continue
        delta = minus(point, a)
        u = dot(delta, perp) / det
        q = cross(delta, edge_b)
        v = dot(direction, q) / det
        t = dot(edge_c, q) / det
        if min(u, v, 1 - u - v) >= -1e-10 and t > 0:
            hits.append(t)
    unique = []
    for distance in sorted(hits):
        if not unique or distance - unique[-1] > 1e-7:
            unique.append(distance)
    return unique


def contains(mesh, point):
    return len(ray_hits(mesh, point)) % 2 == 1


def vertical_surfaces(mesh, x, z):
    return [distance - 1000 for distance in ray_hits(mesh, (x, -1000, z), (0, 1, 0))]


def signed_volume(mesh):
    vertices = vertices_mm(mesh)
    return sum(dot(vertices[i], cross(vertices[j], vertices[k]))
               for i, j, k in mesh["triangles"]) / 6


def inside_box(point, lower, upper):
    return all(a < p < b for p, a, b in zip(point, lower, upper))


def solid_box(lower, upper):
    x0, y0, z0 = lower
    x1, y1, z1 = upper
    return {
        "vertices": [(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1),
                     (x0, y1, z0), (x1, y1, z0), (x1, y1, z1), (x0, y1, z1)],
        "triangles": [(0, 1, 2), (0, 2, 3), (4, 6, 5), (4, 7, 6),
                      (0, 4, 5), (0, 5, 1), (1, 5, 6), (1, 6, 2),
                      (2, 6, 7), (2, 7, 3), (3, 7, 4), (3, 4, 0)],
    }


def rotate(x, z, sign=1):
    return (Fraction(4 * sign * x - 3 * z, 5), Fraction(3 * sign * x + 4 * z, 5))


def seed_order(size, state):
    # Reconstruct the permutation from the spec's unsigned LCG, independently of the generator.
    order = list(range(size))
    for length in reversed(range(2, size + 1)):
        state = (1664525 * state + 1013904223) & 0xffffffff
        pick = state % length
        order[length - 1], order[pick] = order[pick], order[length - 1]
    return order


class FixtureAcceptance(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.scratch = TemporaryDirectory(prefix="ac123-0933-")
        cls.addClassCleanup(cls.scratch.cleanup)
        cls.root = Path(cls.scratch.name)
        cls.first = cls.root / "a"
        cls.second = cls.root / "b"
        for directory in (cls.first, cls.second):
            directory.mkdir()
            result = cls.cli("--generate", directory / "out", cwd=directory)
            if result.returncode:
                raise RuntimeError(result.stderr)
        cls.payloads = {name: (cls.first / "out" / name).read_bytes() for name in FILES}
        cls.manifest = json.loads(cls.payloads["manifest.json"])
        cls.meshes = json.loads(cls.payloads["meshes.json"])
        cls.cases = json.loads(cls.payloads["expectations.json"])

    @staticmethod
    def cli(command, *args, cwd):
        return subprocess.run(
            [sys.executable, "-B", str(TOOL), command, *map(str, args)],
            cwd=cwd, capture_output=True, text=True, check=False,
        )

    def assert_point(self, name, point, expected):
        case = self.cases[name]
        occupied = any(contains(self.meshes[part["mesh"]], minus(point, part["offset"]))
                       for part in case["parts"])
        self.assertEqual(occupied, expected, f"{name} at {point} mm")

    def test_inventory_is_identical_from_two_clean_working_directories(self):
        for directory in (self.first, self.second):
            out = directory / "out"
            self.assertEqual({path.name for path in out.iterdir()}, FILES)
            for name, expected in self.payloads.items():
                self.assertEqual((out / name).read_bytes(), expected)
                self.assertTrue(expected.endswith(b"\n"))
                self.assertNotIn(b"\r", expected)
            result = self.cli("--check", out, cwd=directory)
            self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(self.manifest["schema"], "ac123-fixtures/v1")
        self.assertEqual(self.manifest["units"], "mm")
        self.assertEqual(self.manifest["up"], "Y")
        self.assertEqual(self.manifest["handedness"], "right")
        self.assertEqual(self.manifest["sha256"], {
            filename: hashlib.sha256(data).hexdigest()
            for filename, data in self.payloads.items() if filename != "manifest.json"
        })
        self.assertTrue({
            "door-650-p0", "tunnel", "arch", "furniture", "stair", "ramp",
            "thin-wall", "cave", "prop", "building",
        } <= set(self.cases))
        self.assertEqual(self.manifest["scene"], "building-100")
        self.assertEqual(self.manifest["profile"], {
            "radius": 300, "height": 1800, "side_reserve": 20, "head_reserve": 20,
            "max_step": 200, "max_slope_degrees": 30,
        })

    def test_checker_refuses_unknown_duplicate_missing_malformed_and_corrupt_data(self):
        def encode(value):
            return (json.dumps(value, sort_keys=True, separators=(",", ":")) + "\n").encode()

        unknown = deepcopy(self.manifest)
        unknown["schema"] = "ac123-fixtures/v2"
        duplicate = deepcopy(self.manifest)
        duplicate["instances"][1]["id"] = 0
        corrupt = deepcopy(self.manifest)
        corrupt["sha256"]["meshes.json"] = "0" * 64
        missing = deepcopy(self.cases)
        del missing["arch"]
        nonfinite = deepcopy(self.meshes)
        nonfinite["arch"]["vertices"][0][0] = float("nan")
        invalid_index = deepcopy(self.meshes)
        invalid_index["arch"]["triangles"][0][0] = len(invalid_index["arch"]["vertices"])
        for issue, filename, content in [
            ("unknown schema", "manifest.json", unknown),
            ("duplicate ID", "manifest.json", duplicate),
            ("corrupt hash", "manifest.json", corrupt),
            ("missing answer", "expectations.json", missing),
            ("nonfinite coordinate", "meshes.json", nonfinite),
            ("invalid index", "meshes.json", invalid_index),
        ]:
            with self.subTest(issue=issue):
                with TemporaryDirectory(dir=self.root) as directory:
                    out = Path(directory)
                    changed = dict(self.payloads)
                    changed[filename] = encode(content)
                    if filename != "manifest.json":
                        manifest = deepcopy(self.manifest)
                        manifest["sha256"][filename] = hashlib.sha256(changed[filename]).hexdigest()
                        changed["manifest.json"] = encode(manifest)
                    for name, payload in changed.items():
                        (out / name).write_bytes(payload)
                    result = self.cli("--check", out, cwd=self.root)
                    self.assertNotEqual(result.returncode, 0, result.stdout)

    def test_closed_meshes_have_matched_edges_and_outward_winding(self):
        for name, mesh in self.meshes.items():
            points = mesh["vertices"]
            self.assertTrue(all(type(v) is int for point in points for v in point), name)
            edges = Counter()
            for face in mesh["triangles"]:
                self.assertEqual(len(set(face)), 3, name)
                self.assertTrue(all(type(i) is int and 0 <= i < len(points) for i in face), name)
                a, b, c = (points[i] for i in face)
                normal = cross(minus(b, a), minus(c, a))
                self.assertEqual(normal == (0, 0, 0), name == "degenerate", name)
                for begin, end in zip(face, face[1:] + face[:1]):
                    edges[begin, end] += 1
            if name not in {"sheet", "degenerate"}:
                self.assertTrue(all(count == edges[b, a] == 1
                                    for (a, b), count in edges.items()), name)
                self.assertGreater(signed_volume(mesh), 0, name)
            elif name == "sheet":
                self.assertTrue(all(point[2] == 0 for point in points))
                self.assertTrue(any(edges[b, a] == 0 for a, b in edges))

    def test_every_published_witness_and_floor_agree_with_meshes(self):
        for name, case in self.cases.items():
            for field in ("solids", "voids"):
                for point in case[field]:
                    self.assert_point(name, point, field == "solids")
            if case.get("invalid") or case.get("geometry_only"):
                continue
            floor = self.meshes[case["floor"]]
            self.assertNotIn(case["floor"], [part["mesh"] for part in case["parts"]], name)
            vx, vy, vz = zip(*floor["vertices"])
            self.assertEqual((min(vy), max(vy)), (-100, 0), name)
            if name.startswith("building"):
                self.assertEqual((min(vx), max(vx), min(vz), max(vz)),
                                 (-6000, 6000, -2000, 13000))
                continue
            verts = vertices_mm(self.meshes[case["parts"][0]["mesh"]])
            xs = [x for x, _, _ in verts]
            zs = [z for _, _, z in verts]
            for route in case["paths"]:
                for x, z in route["points"]:
                    xs.append(x)
                    zs.append(z)
            self.assertEqual((min(vx), max(vx), min(vz), max(vz)),
                             (min(xs) - 1000, max(xs) + 1000,
                              min(zs) - 1000, max(zs) + 1000), name)

    def test_protected_insets_and_local_region_dimensions_are_published(self):
        for name, case in self.cases.items():
            self.assertEqual(len(case["regions"]), len(case["parts"]), name)
            self.assertTrue(all(region["kind"] for region in case["regions"]), name)
            if not case.get("invalid"):
                self.assertEqual(case["insets_mm"],
                                 {"empty": 25, "solid": 2 if name == "thin-wall" else 5},
                                 name)

        window, = self.cases["thin-wall"]["regions"]
        self.assertEqual(window["wall"], [3600, 2600, 12])
        self.assertEqual(window["aperture_x"], [-500, 500])
        self.assertEqual(window["aperture_y"], [950, 1750])
        beam, = self.cases["tunnel-low"]["regions"]
        self.assertEqual(beam["bore"], [1100, 2100])
        self.assertEqual(beam["ceiling_override"], [2960, 3040, 1750])
        self.assertEqual(self.cases["building-wide"]["regions"][0]["aperture"], [900, 2100])
        self.assertEqual(self.cases["building-wide"]["regions"][1],
                         self.cases["building-p10"]["regions"][1])
    def test_door_reserve_and_physical_overlap_use_both_jambs(self):
        for width, padding, surplus, physical_overlap in [
            (639, 0, -1, 0), (640, 0, 0, 0), (641, 0, 1, 0),
            (659, 10, -1, 0), (660, 10, 0, 0), (661, 10, 1, 0),
            (650, 0, 10, 0), (650, 10, -10, 0), (580, 0, -60, 20),
            (900, 10, 240, 0),
        ]:
            name = f"door-{width}-p{padding}"
            with self.subTest(case=name):
                case = self.cases[name]
                mesh = self.meshes[f"door-{width}"]
                for direction in ((1, 0, 0), (-1, 0, 0)):
                    self.assertEqual(ray_hits(mesh, (0, 1000, 0), direction), [width / 2, 1500])
                self.assertEqual(vertical_surfaces(mesh, 0, 0), [2100, 3000])
                self.assertEqual(vertical_surfaces(mesh, 1000, 0), [0, 3000])
                self.assertEqual(case["padding_mm"], padding)
                center, jamb = case["paths"]
                self.assertEqual(center["points"], [[0, -1200], [0, 1200]])
                self.assertEqual(jamb["points"], [[1000, -1200], [1000, 1200]])
                self.assertEqual(jamb["state"], "blocked")
                self.assertEqual(center["surplus_mm"], surplus)
                self.assertEqual(center["physical_overlap_mm"], physical_overlap)
                self.assertEqual(center["state"],
                                 {-1: "blocked", 0: "caution", 1: "clear"}[
                                     (surplus > 0) - (surplus < 0)])

    def test_beam_hides_between_clear_endpoints_in_both_directions(self):
        for name, expected in (("tunnel", "clear"), ("tunnel-low", "blocked")):
            mesh = self.meshes[name]
            center, sidewall = self.cases[name]["paths"]
            self.assertEqual(center["points"], [[0, -800], [0, 6800]])
            self.assertEqual(center["state"], expected)
            self.assertEqual(sidewall["state"], "blocked")
            self.assertEqual(vertical_surfaces(mesh, 1000, 3000), [0, 2600])
            for z in (1000, 2959, 3041, 5000):
                self.assertEqual(vertical_surfaces(mesh, 0, z), [2100, 2600])
            self.assertEqual(vertical_surfaces(mesh, 0, 3000),
                             [1750 if name == "tunnel-low" else 2100, 2600])
            for start, direction in ((-800, 1), (6800, -1)):
                distances = ray_hits(mesh, (0, 1790, start), (0, 0, direction))
                self.assertEqual(distances, [3760, 3840] if name == "tunnel-low" else [])
                self.assertFalse(contains(mesh, (0, 1790, start)))

    def test_low_sill_blocks_the_open_tunnel_with_signed_clearance_in_both_directions(self):
        checker = run_path(str(TOOL))
        case = deepcopy(self.cases["tunnel"])
        center = case["paths"][0]
        sill = solid_box((-550, 0, 1490), (550, 800, 1510))
        meshes = dict(self.meshes, sill=sill)
        case["parts"].append({"mesh": "sill", "offset": [0, 0, 0]})
        case["regions"].append({"kind": "sill"})
        profile = self.manifest["profile"]

        # The capsule axis crosses the front or back face, so its distance to
        # material is zero there. An endpoint check or a crown ray misses.
        self.assertEqual(ray_hits(sill, (0, 300, -800), (0, 0, 1)), [2290, 2310])
        self.assertEqual(ray_hits(sill, (0, 1790, -800), (0, 0, 1)), [])
        for x, z in center["points"]:
            self.assertFalse(contains(sill, (x, 300, z)))
        open_triangles = list(checker["obstacles"](self.meshes, self.cases["tunnel"]))
        triangles = list(checker["obstacles"](meshes, case))
        for reverse in (False, True):
            with self.subTest(reverse=reverse):
                # Sidewalls are 550 mm from the axis, the nearest obstacle.
                self.assertEqual(checker["swept_state"](center, open_triangles, profile, 0, reverse),
                                 ("clear", "tunnel", 230))
                self.assertEqual(checker["swept_state"](center, triangles, profile, 0, reverse),
                                 ("blocked", "sill", -320))
                ordered = deepcopy(case)
                if reverse:
                    ordered["paths"][0]["points"].reverse()
                with self.assertRaisesRegex(ValueError, r"sill reserve -320 mm, blocked expected clear"):
                    checker["verify"](meshes, {"tunnel": ordered})

    def test_a_route_enclosed_by_solid_is_rejected_even_with_distant_faces(self):
        checker = run_path(str(TOOL))
        case = deepcopy(self.cases["tunnel"])
        case["paths"] = [dict(case["paths"][0], points=[[0, 5100], [0, 5200]])]
        plug = solid_box((-500, -100, 4500), (500, 2050, 5800))
        # This shorter path stays within the tunnel envelope. Extend the
        # floor by 1000 mm from the tunnel's x and z bounds.
        floor = solid_box((-2400, -100, -1000), (2400, 0, 7000))
        meshes = dict(self.meshes, plug=plug)
        meshes[case["floor"]] = floor
        case["parts"].append({"mesh": "plug", "offset": [0, 0, 0]})
        case["regions"].append({"kind": "plug"})

        # All of the axis lies in material, at least 400 mm from its closest
        # face. This exceeds the inflated 320 mm radius.
        self.assertFalse(list(checker["errors"](meshes, case)))
        for x, z in case["paths"][0]["points"]:
            for y in (300, 1500):
                self.assertTrue(contains(plug, (x, y, z)))
        with self.assertRaisesRegex(ValueError, r"plug reserve -720 mm, blocked expected clear"):
            checker["verify"](meshes, {"tunnel": case})

    def test_arch_uses_twenty_four_rounded_chords_and_has_a_blocking_pier(self):
        arc_expected = []
        for i in range(25):
            angle = i * math.pi / 24
            x = -600 * math.cos(angle)
            y = 600 * math.sin(angle)
            rounded_x = math.copysign(math.floor(abs(x) + 0.5), x)
            arc_expected.append((rounded_x, 1600 + math.floor(y + 0.5)))
        mesh = self.meshes["arch"]
        arc_actual = sorted({(x, y) for x, y, _ in mesh["vertices"] if 1600 <= y <= 2200})
        self.assertEqual(arc_actual, arc_expected)
        for (ax, ay), (bx, by) in zip(arc_actual, arc_actual[1:]):
            x, y = (ax + bx) / 2, (ay + by) / 2
            self.assertLess(abs(math.hypot(x, y - 1600) - 600), 3)
            self.assertAlmostEqual(vertical_surfaces(mesh, x, 0)[0], y)
        self.assert_point("arch", [0, 2100, 0], False)
        self.assert_point("arch", [550, 2000, 0], True)
        self.assertFalse(any(contains(mesh, (x, y, 0))
                             for x in (-320, 0, 320) for y in (100, 1500, 1820)))
        self.assertTrue(contains(mesh, (650, 1500, 0)))
        self.assertEqual([(route["points"][0][0], route["state"])
                          for route in self.cases["arch"]["paths"]],
                         [(0, "clear"), (350, "blocked")])

    def test_furniture_and_window_keep_voids_with_different_route_outcomes(self):
        table = self.meshes["furniture"]
        self.assertEqual(vertical_surfaces(table, 0, 0), [740, 800])
        for x in (-820, 820):
            for z in (-420, 420):
                self.assertEqual(vertical_surfaces(table, x, z), [0, 800])
        self.assertEqual(ray_hits(table, (0, 400, -1300), (0, 0, 1)), [])
        self.assertEqual(ray_hits(table, (0, 770, -1300), (0, 0, 1)), [800, 1800])
        self.assertEqual(ray_hits(table, (1400, 770, -1300), (0, 0, 1)), [])
        adult, child, bypass = self.cases["furniture"]["paths"]
        self.assertEqual([adult["state"], child["state"], bypass["state"]],
                         ["blocked", "clear", "clear"])
        self.assertEqual(child["profile"], {"height": 600, "radius": 150})
        self.assertEqual(740 - (child["profile"]["height"] + 20), 120)
        self.assertEqual(1400 - 900 - 320, 180)

        wall = self.meshes["thin-wall"]
        self.assertEqual(vertical_surfaces(wall, 0, 0), [0, 950, 1750, 2600])
        self.assertEqual(ray_hits(wall, (0, 500, -1000), (0, 0, 1)), [994, 1006])
        self.assertEqual(ray_hits(wall, (0, 1300, -1000), (0, 0, 1)), [])
        self.assertEqual(ray_hits(wall, (2300, 500, -1000), (0, 0, 1)), [])
        self.assertEqual(2300 - 1800 - 320, 180)
        self.assertEqual([p["state"] for p in self.cases["thin-wall"]["paths"]],
                         ["blocked", "clear"])

    def test_steps_and_inclines_have_measured_support_and_signed_policy_clearance(self):
        for name, first_height in [("stair", 180), ("stair-high", 240)]:
            mesh = self.meshes[name]
            route, = self.cases[name]["paths"]
            expected = [0] + [first_height + 180 * i for i in range(8)]
            expected.append(expected[-1])
            self.assertEqual(route["support_y"], expected)
            for (x, z), y in zip(route["points"][1:], expected[1:]):
                self.assertEqual(vertical_surfaces(mesh, x, z), [0, y], f"{name} at z={z}")
                self.assert_point(name, [x, y + 30, z], False)
                self.assert_point(name, [x, y - 6, z], True)
            highest_rise = max(b - a for a, b in zip(expected, expected[1:]))
            self.assertEqual(200 - highest_rise, 20 if name == "stair" else -40)
            self.assertEqual(route["state"], "clear" if highest_rise <= 200 else "blocked")

        for name, rise in [("ramp", 1440), ("ramp-steep", 2240)]:
            mesh = self.meshes[name]
            route, = self.cases[name]["paths"]
            grade = Fraction(rise, 3200)
            for (x, z), authored in zip(route["points"][1:-1], route["support_y"][1:-1]):
                support = z * grade
                self.assertEqual(vertical_surfaces(mesh, x, z), [0, support])
                self.assertEqual(authored, support)
            self.assertEqual(vertical_surfaces(mesh, 0, 4000), [0, rise])
            self.assertEqual(route["support_y"][-1], rise)
            clearance = 30 - math.degrees(math.atan(grade))
            self.assertEqual(route["state"], "clear" if clearance > 0 else "blocked")
            self.assertEqual(route["motion"], "tangent")
            # Solve normal contact at mid-slope and at the face-to-crest transition.
            radius = 300
            normal_length = math.hypot(1, grade)
            for contact_z in (1600, 3200):
                center_z = contact_z - radius * grade / normal_length
                center_y = contact_z * grade + radius / normal_length
                self.assertAlmostEqual((center_y - center_z * grade) / normal_length, radius)
                self.assertGreater(center_y - center_z * grade, radius)
                self.assert_point(name, [0, contact_z * grade - 6, contact_z], True)
                self.assert_point(name, [0, contact_z * grade + 26, contact_z], False)

    def test_nominal_step_and_grade_do_not_excuse_missing_support_width(self):
        checker = run_path(str(TOOL))
        for name, patch_run in (("stair", 400), ("ramp", 3200)):
            with self.subTest(case=name):
                case = self.cases[name]
                full = self.meshes[name]
                narrow = dict(full, vertices=[(3 * x // 4, y, z) for x, y, z in full["vertices"]])
                meshes = dict(self.meshes, **{name: narrow})
                self.assertFalse(list(checker["errors"](meshes, case)))
                self.assertEqual(vertical_surfaces(narrow, 0, 200), vertical_surfaces(full, 0, 200))
                self.assertEqual(vertical_surfaces(narrow, 700, 200), [])
                self.assertTrue(vertical_surfaces(full, 700, 200))
                missing_area = (1600 - 1200) * patch_run
                message = f"{name}: support patch 0 missing {missing_area:g} square mm"
                with self.assertRaisesRegex(ValueError, re.escape(message)):
                    checker["verify"](meshes, {name: case})

    def test_cave_section_centers_leave_normal_clearance_while_straight_path_hits(self):
        mesh = self.meshes["cave"]
        follow, straight = self.cases["cave"]["paths"]
        self.assertEqual(follow["points"],
                         [[0, -800], [0, 0], [900, 2000], [-900, 4000], [0, 6000], [0, 6800]])
        self.assertEqual([follow["state"], straight["state"]], ["clear", "blocked"])
        for x, z in [(450, 1000), (900, 2000), (0, 3000), (-900, 4000), (-450, 5000)]:
            for side in (-1, 1):
                self.assertEqual(ray_hits(mesh, (x, 1000, z), (side, 0, 0)),
                                 [800, 2400 - side * x])
            self.assertEqual(vertical_surfaces(mesh, x, z), [2500, 3200])
            self.assert_point("cave", [x, 1820, z], False)
        # The centerline is Lipschitz even across bends. At any path station,
        # a horizontal disc of radius 320 can depart from the shifted aperture
        # center by at most 320 * hypot(1, max sideways grade).
        max_grade = max(abs(b[0] - a[0]) / abs(b[1] - a[1])
                        for a, b in zip(follow["points"], follow["points"][1:]))
        half_width_at_crown = 800 - (1820 - 1700) * 300 / 600
        for x, z in [(450, 1000), (0, 3000), (-450, 5000)]:
            for side in (-1, 1):
                hit, _ = ray_hits(mesh, (x, 1820, z), (side, 0, 0))
                self.assertAlmostEqual(hit, half_width_at_crown)
        self.assertGreater(half_width_at_crown / math.hypot(1, max_grade) - 320, 230)
        self.assert_point("cave", [0, 1000, 2000], True)
        self.assert_point("cave", [0, 1000, 4000], True)

    def test_prop_transform_preserves_notch_and_shell_preserves_hollow_volume(self):
        for name, sign in [("prop", 1), ("prop-mirror", -1)]:
            mesh = self.meshes[name]
            expected_volume = (1600 * 400 * 2 - 400 ** 2) * 1200
            self.assertEqual(signed_volume(mesh), expected_volume)
            for xp, zp, solid in [(1000, 1000, False), (1000, 200, True), (200, 1000, True)]:
                x, z = rotate(xp, zp, sign)
                self.assert_point(name, (x, 600, z), solid)
            clear, blocked = self.cases[name]["paths"]
            self.assertEqual(clear["points"], [list(rotate(1000, z, sign)) for z in (2400, 1000)])
            self.assertEqual(blocked["points"], [list(rotate(1000, z, sign)) for z in (1000, -600)])
            self.assertEqual([clear["state"], blocked["state"]], ["clear", "blocked"])
            self.assertEqual(1000 - 400 - 320, 280)

        for name, pair in [("prop-1-1000", [1, 1000]), ("prop-1000-1", [1000, 1])]:
            case = self.cases[name]
            self.assertEqual(case["scale"], pair)
            scale = Fraction(*case["scale"])
            mesh = dict(self.meshes[case["parts"][0]["mesh"]], scale=pair)
            x, z = rotate(1000, 1000)
            self.assertFalse(contains(mesh, tuple(scale * p for p in (x, 600, z))))
            x, z = rotate(200, 1000)
            self.assertTrue(contains(mesh, tuple(scale * p for p in (x, 600, z))))
            self.assertEqual(signed_volume(mesh), expected_volume * scale ** 3)
            self.assertEqual((600 * scale) - (300 + 20) * scale, 280 * scale)

        mesh = self.meshes["nested"]
        self.assertEqual(vertical_surfaces(mesh, 0, 0), [0, 500, 1500, 2000])
        self.assertEqual(signed_volume(mesh), 2000 ** 3 - 1000 ** 3)
        self.assert_point("nested", [0, 1000, 0], False)
        self.assert_point("nested", [750, 1000, 0], True)
        for name in ("sheet", "degenerate"):
            case = self.cases[name]
            self.assertTrue(case["invalid"])
            self.assertTrue(case["paths"])
            self.assertTrue(all(route["state"] == "unknown" for route in case["paths"]))

    def test_scaled_props_report_notch_clearance_in_world_millimetres(self):
        checker = run_path(str(TOOL))
        for name, expected in (("prop", "280"), ("prop-1-1000", "0.28"), ("prop-1000-1", "280000")):
            with self.subTest(case=name):
                case = deepcopy(self.cases[name])
                notch = case["paths"][0]
                self.assertEqual(notch["state"], "clear")
                # The rotated basis is orthonormal. In its unrotated plane the
                # closest wall is 600 mm away, leaving 280 mm before scaling.
                notch["state"] = "blocked"
                message = f"prop reserve {expected} mm, clear expected blocked"
                with self.assertRaisesRegex(ValueError, re.escape(message) + "$"):
                    checker["verify"](self.meshes, {name: case})

    def test_bad_window_leg_notch_and_beam_destroy_independent_witnesses(self):
        result = self.cli("--self-test", cwd=self.root)
        self.assertEqual(result.returncode, 0, result.stderr)
        window = (0, 1300, 0)
        self.assert_point("thin-wall", window, False)
        self.assertTrue(inside_box(window, (-1800, 0, -6), (1800, 2600, 6)))

        missing_leg = (820, 400, -420)
        self.assert_point("furniture", missing_leg, True)
        remaining = [((-900, 740, -500), (900, 800, 500))]
        remaining += [((x - 50, 0, z - 50), (x + 50, 740, z + 50))
                      for x, z in [(-820, -420), (-820, 420), (820, 420)]]
        self.assertFalse(any(inside_box(missing_leg, *box) for box in remaining))

        x, z = rotate(1000, 1000)
        notch = (x, 600, z)
        self.assert_point("prop", notch, False)
        self.assertTrue(inside_box(notch, (-960, 0, 0), (1280, 1200, 1520)))

        beam = (0, 1790, 3000)
        self.assert_point("tunnel-low", beam, True)
        self.assert_point("tunnel", beam, False)

    def test_narrow_landing_connector_fails_even_when_center_witness_is_solid(self):
        checker = run_path(str(TOOL))
        case = self.cases["building"]
        checker["verify"](self.meshes, {"building": case})

        narrow = solid_box((1450, 0, 9950), (1550, 1440, 10050))
        self.assertTrue(contains(narrow, (1500, 1400, 10000)))
        meshes = dict(self.meshes, connector=narrow)
        self.assertFalse(list(checker["errors"](meshes, case)))

        # Measure the landing intervals along the crosswalk from x=0 to x=3000.
        ray = (1, 0, 0)
        stair_end, = ray_hits(self.meshes["stair"], (0, 1400, 4000), ray)
        connector_start, connector_end = ray_hits(narrow, (0, 1400, 10000), ray)
        ramp_start, _ = ray_hits(self.meshes["ramp"], (-3000, 1400, 4000), ray)
        self.assertEqual((stair_end, connector_start, connector_end, ramp_start),
                         (800, 1450, 1550, 2200))
        self.assertEqual((connector_start - stair_end, ramp_start - connector_end), (650, 650))
        missing_area = 1400 * 1200 - 100 * 100
        message = f"connector: support patch 0 missing {missing_area:g} square mm"
        with self.assertRaisesRegex(ValueError, re.escape(message)):
            checker["verify"](meshes, {"building": case})

    def test_translated_landing_connector_fails_even_when_all_witnesses_pass(self):
        checker = run_path(str(TOOL))
        mesh = self.meshes["connector"]
        for name in ("building", "building-p10", "building-wide"):
            with self.subTest(case=name):
                case = deepcopy(self.cases[name])
                connector = next(part for part in case["parts"] if part["mesh"] == "connector")
                connector["offset"][0] += 650

                # The translation leaves the center solid but opens a 650 mm
                # gap between the stairs and the connector along z=10000.
                center = (1500, 1400, 10000)
                self.assertTrue(contains(mesh, minus(center, connector["offset"])))
                left_edge, _ = ray_hits(
                    mesh, minus((0, 1400, 10000), connector["offset"]), (1, 0, 0)
                )
                stair_end, = ray_hits(self.meshes["stair"], (0, 1400, 4000), (1, 0, 0))
                self.assertEqual(left_edge - stair_end, 650)
                self.assertFalse(list(checker["errors"](self.meshes, case)))
                with self.assertRaisesRegex(ValueError, rf"{name}: connector placement"):
                    checker["verify"](self.meshes, {name: case})

    def test_shuffled_inputs_preserve_identity_and_building_edit_is_local(self):
        manifest = self.manifest
        self.assertEqual(manifest["seeds"], {"triangles": 1230933, "instances": 1230934})
        for name, mesh in self.meshes.items():
            order = seed_order(len(mesh["triangles"]), 1230933)
            self.assertEqual(mesh["order"], order, name)
            shuffled = dict(mesh, triangles=[mesh["triangles"][i] for i in order])
            self.assertEqual(signed_volume(mesh), signed_volume(shuffled), name)
        instances = manifest["instances"]
        self.assertEqual(instances, [
            {"id": row * 10 + column, "offset": [16000 * column, 0, 20000 * row]}
            for row in range(10) for column in range(10)
        ])
        self.assertEqual(manifest["order"], seed_order(100, 1230934))
        self.assertEqual(manifest["edit"], {"id": 37, "replacement": "building-wide"})
        prototype = self.cases[manifest["prototype"]]
        edited = self.cases[manifest["edit"]["replacement"]]
        expected_parts = [
            ("door-650", [0, 0, 0]), ("arch", [0, 0, 3000]), ("stair", [0, 0, 6000]),
            ("ramp", [3000, 0, 6000]), ("furniture", [-3000, 0, 1200]),
            ("furniture", [-3000, 0, 4400]), ("furniture", [3000, 0, 1200]),
            ("furniture", [3000, 0, 4400]), ("connector", [0, 0, 0]),
        ]
        self.assertEqual([(p["mesh"], p["offset"]) for p in prototype["parts"]], expected_parts)
        self.assertEqual(edited["parts"][0]["mesh"], "door-900")
        self.assertEqual(edited["parts"][1:], prototype["parts"][1:])
        self.assertEqual(prototype["lock"], {"part": 1, "witness": [-900, 900, 3000]})
        self.assertEqual(edited["lock"], prototype["lock"])
        self.assert_point("building-wide", [-900, 900, 3000], True)
        self.assertEqual(vertical_surfaces(self.meshes["connector"], 1500, 10000), [0, 1440])
        walk = [[0, -1200], [0, 0], [0, 3000], [0, 6000], [0, 10000],
                [3000, 10000], [3000, 9200], [3000, 6000], [3000, 5500]]
        for case, door_width in [(self.cases["building"], 650), (prototype, 650), (edited, 900)]:
            self.assertEqual(case["paths"][0]["points"], walk)
            effective_radius = 320 + case["padding_mm"]
            # Continuous flat spans have a single limiting door. Both the
            # landing turn and the table bypass have greater reserve.
            self.assertGreater(10400 - 10000, effective_radius)
            self.assertGreater(5500 - (4400 + 500), effective_radius)
            self.assertGreater(3000 - 900, effective_radius)
            self.assertEqual(case["paths"][0]["state"],
                             "clear" if door_width > 2 * effective_radius else "blocked")
            self.assertEqual(case["paths"][1]["state"], "blocked")
            self.assertEqual(case["paths"][0]["support_y"], [0, 0, 0, 0, 1440, 1440, 1440, 0, 0])

        def replay(order, edit):
            records = {}
            for index in order:
                instance = instances[index]
                case = edited if edit and instance["id"] == manifest["edit"]["id"] else prototype
                x, _, z = instance["offset"]
                points = tuple((x + px, z + pz) for px, pz in case["paths"][0]["points"])
                lock = tuple(p + d for p, d in zip(case["lock"]["witness"], instance["offset"]))
                records[instance["id"]] = (points, case["paths"][0]["state"],
                                          case["parts"][0]["mesh"], lock)
            return records

        before = replay(range(100), False)
        self.assertEqual(replay(manifest["order"], False), before)
        after = replay(manifest["order"], True)
        self.assertEqual([key for key in before if before[key] == after[key]],
                         [key for key in range(100) if key != 37])
        self.assertEqual(before[37][1:], ("blocked", "door-650", (111100, 900, 63000)))
        self.assertEqual(after[37][1:], ("clear", "door-900", (111100, 900, 63000)))


if __name__ == "__main__":
    unittest.main()
