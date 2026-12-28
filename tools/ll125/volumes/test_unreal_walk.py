# SPDX-License-Identifier: GPL-2.0-or-later
"""CPU regression checks and a read-only audit of Unreal controller traces.

Run with --capture NORTHLIGHT --stairs STAIRS_TXT to check a fresh capture.
Run with --archived-stall NORTHLIGHT --stairs STAIRS_TXT to replay a known failure.
Trace checks cannot establish tick rate, grounding, collision provenance or cleanup.
"""
import argparse
from bisect import bisect_left
import json
from math import hypot, isfinite
from pathlib import Path
import re
import unittest


TOOL = Path(__file__).parent
SOURCE = (TOOL / "probes/HubObserve.cpp").read_text(encoding="utf8")
ROUTES = [(stair, direction) for stair in range(1, 5) for direction in ("up", "down")]
FLAT = [(-60, 0, 0), (60, 0, 0)]
TRACE_ROW = re.compile(r"(-?\d+) (\d+) X=(\S+) Y=(\S+) Z=(\S+)")
TICKS_PER_POINT = 60


def paths(text):
    courses = [[] for _ in ROUTES]
    for row in text.splitlines():
        route, x, y, z = row.split()
        route = int(route)
        if 0 <= route < len(ROUTES):
            point = tuple(float(value) * 100 for value in (z, x, y))
            if not all(map(isfinite, point)):
                raise ValueError(f"nonfinite waypoint for route {route}")
            courses[route].append(point)
    if not all(courses):
        raise ValueError("missing stair waypoints")
    return courses


def traces(text, indices):
    tracks = {index: [] for index in indices}
    previous = min(indices)
    for row in text.splitlines():
        match = TRACE_ROW.fullmatch(row)
        if not match:
            raise ValueError(f"invalid trace row {row!r}")
        route, tick = map(int, match.group(1, 2))
        point = tuple(map(float, match.group(3, 4, 5)))
        if route not in tracks or route < previous:
            raise ValueError(f"unexpected or out-of-order route {route}")
        if tick != len(tracks[route]) + 1:
            raise ValueError(f"route {route}: missing or duplicate tick {tick}")
        if not all(map(isfinite, point)):
            raise ValueError(f"route {route}: nonfinite feet position at tick {tick}")
        tracks[route].append(point)
        previous = route
    return tracks


def horizontal(a, b):
    return hypot(a[0] - b[0], a[1] - b[1])


def reached_point(feet, goal):
    # FVector::ToString rounds the captured axes to a thousandth of a centimetre.
    return horizontal(feet, goal) <= 4.501 and abs(feet[2] - goal[2]) <= 27.001


def path_error(track, goals):
    if not track:
        return "no per-tick feet records"
    if not any(horizontal(point, track[0]) > 4.5 for point in track):
        return "no horizontal travel beyond 4.5 cm"
    if not reached_point(track[-1], goals[-1]):
        return "last feet position is outside destination tolerance"
    # Feet can come within tolerance before the controller is grounded. Keep
    # every feasible arrival tick and require the final waypoint at the last tick.
    previous = [0]
    for index, goal in enumerate(goals, 1):
        after = previous[0] + 1
        before = min(previous[-1] + TICKS_PER_POINT, len(track))
        candidates = range(after, before + 1) if index < len(goals) else (len(track),)
        arrivals = []
        for tick in candidates:
            prior = bisect_left(previous, tick)
            if prior and tick - previous[prior - 1] <= TICKS_PER_POINT:
                if reached_point(track[tick - 1], goal):
                    arrivals.append(tick)
        if not arrivals:
            return f"waypoint {index} has no feet sample within its tick budget"
        previous = arrivals
    return None


def flat_error(text):
    lines = text.splitlines()
    if not lines or lines[-1] != "PASS":
        return "flat control did not report PASS"
    track = traces("\n".join(lines[:-1]), [-1])[-1]
    if len(track) > len(FLAT) * TICKS_PER_POINT:
        return "flat control exceeded its tick budget"
    return path_error(track, FLAT)


def stair_errors(summary, track, courses):
    errors = []
    if not isinstance(summary, list) or len(summary) != len(ROUTES):
        return ["expected eight stair summaries"]
    for index, (result, course) in enumerate(zip(summary, courses)):
        stair, direction = ROUTES[index]
        label = f"stair {stair} {direction}"
        feet = track[index]
        if not isinstance(result, dict):
            errors.append(f"{label}: expected a summary object")
            continue
        if (type(result.get("stair")) is not int or result["stair"] != stair
                or result.get("direction") != direction or result.get("method") != "controller"):
            errors.append(f"{label}: summary is out of order or has the wrong method")
        if type(result.get("ticks")) is not int or result["ticks"] != len(feet):
            errors.append(f"{label}: summary ticks disagree with the feet records")
        if len(feet) > len(course) * TICKS_PER_POINT:
            errors.append(f"{label}: trace exceeded its tick budget")
        if result.get("reached") is not True:
            errors.append(f"{label}: controller did not reach the destination")
        error = path_error(feet, course)
        if error:
            errors.append(f"{label}: {error}")
    return errors


def load_stairs(capture):
    summary = json.loads((capture / "unreal-walks.json").read_text(encoding="utf-8-sig"))
    track = traces((capture / "unreal-track.txt").read_text(encoding="utf-8-sig"),
                   range(len(ROUTES)))
    return summary, track


def audit(capture, courses):
    summary, track = load_stairs(capture)
    control = capture / "unreal-flat.txt"
    flat = flat_error(control.read_text(encoding="utf-8-sig")) if control.is_file() else "missing file"
    return ([f"unreal-flat.txt: {flat}"] if flat else []) + stair_errors(summary, track, courses)


class WalkSource(unittest.TestCase):
    """Static guards for the staged C++ probe, independent of local UE installs."""

    def test_running_world_drives_horizontal_grounded_movement(self):
        self.assertRegex(SOURCE, r"CreateTestWorld\(EWorldType::Game\).*BeginPlayInTestWorld\(")
        move = SOURCE.split("static bool WalkPath", 1)[1].split("static bool WalkFlat", 1)[0]
        self.assertRegex(move, r"(?s)Delta\.Z\s*=\s*0\s*;.*AddMovementInput\(")
        self.assertRegex(move, r"TickTestWorld\(\s*1\.f\s*/\s*60\.f\s*\)")
        self.assertIn("IsMovingOnGround()", move)
        self.assertIn("IsWalkableFloor()", move)
        self.assertNotRegex(move, r"TickComponent\(|SetActor(?:Location|Transform)\w*\(|TeleportTo\(")
        self.assertRegex(move, r"\+\+Ticks,\s*\*Feet\.ToString\(")
        self.assertRegex(move, r"\bT\s*<\s*60\b")
        self.assertRegex(move, r"Dist2D\(Feet,\s*Goal\)\s*<\s*4\.5\b")
        self.assertRegex(move, r"Abs\(Feet\.Z\s*-\s*Goal\.Z\)\s*<\s*27\.")

    def test_flat_control_and_collision_setup_gate_the_stairs(self):
        self.assertRegex(SOURCE, r"(?s)HasBegunPlay\(\)\s*&&\s*WalkFlat\(.*?&&\s*CopyWalkCollision\(")
        self.assertRegex(SOURCE, r"\bReady\s*&&\s*WalkPath\(")
        flat = SOURCE.split("static bool WalkFlat", 1)[1].split("static void ProbeWalks", 1)[0]
        self.assertIn('TEXT("BlockAll")', flat)
        self.assertRegex(flat, r"WalkPath\([^;]*,\s*-1,")
        self.assertIn('TEXT("unreal-flat.txt")', flat)

    def test_collision_uses_linked_mesh_bodies_and_excludes_empty_actors(self):
        self.assertIn("TActorIterator<AStaticMeshActor>", SOURCE)
        copy = SOURCE.split("static bool CopyWalkCollision", 1)[1].split("static bool WalkPath", 1)[0]
        self.assertIn('ActorHasTag(TEXT("BlendityLiveLink"))', copy)
        self.assertIn("IsQueryCollisionEnabled()", copy)
        for getter in ("GetStaticMesh", "GetComponentTransform", "GetCollisionObjectType",
                       "GetCollisionResponseToChannels", "GetCollisionEnabled"):
            with self.subTest(getter=getter):
                self.assertIn(f"Source->{getter}()", copy)
        self.assertIn("IsPhysicsStateCreated()", copy)

    def test_scratch_actors_are_scoped_and_support_uses_the_editor_world(self):
        self.assertRegex(SOURCE, r"ON_SCOPE_EXIT[^{]*\{[^}]*Body->Destroy\(\)")
        self.assertRegex(SOURCE, r"ON_SCOPE_EXIT[^{]*\{[^}]*Floor->Destroy\(\)")
        self.assertIn("GetEditorWorldContext().World()", SOURCE)
        self.assertIn("World->LineTraceSingleByChannel", SOURCE)
        self.assertIn('TEXT("ue-support.txt")', SOURCE)


class TraceRegression(unittest.TestCase):
    def test_invalid_ticks_order_and_coordinates_fail(self):
        for text, message in (
            ("0 2 X=0 Y=0 Z=0", "tick"),
            ("0 1 X=0 Y=0 Z=0\n0 1 X=0 Y=0 Z=0", "tick"),
            ("1 1 X=0 Y=0 Z=0\n0 1 X=0 Y=0 Z=0", "out-of-order"),
            ("0 1 X=nan Y=0 Z=0", "nonfinite"),
        ):
            with self.subTest(text=text):
                with self.assertRaisesRegex(ValueError, message):
                    traces(text, range(8))

    def test_flat_status_cannot_substitute_for_travel(self):
        self.assertEqual(flat_error("-1 1 X=-60 Y=0 Z=100\n-1 2 X=-60 Y=0 Z=0\nPASS\n"),
                         "no horizontal travel beyond 4.5 cm")
        self.assertEqual(flat_error("-1 1 X=-60 Y=0 Z=0\nFAIL\n"),
                         "flat control did not report PASS")

    def test_movement_alone_does_not_establish_destination_or_waypoint_budget(self):
        self.assertEqual(path_error([(-60, 0, 0), (20, 0, 0)], FLAT),
                         "last feet position is outside destination tolerance")
        self.assertEqual(path_error([(-60, 0, 0)] * 120 + [(60, 0, 0)], FLAT),
                         "waypoint 2 has no feet sample within its tick budget")

    def test_early_in_tolerance_sample_does_not_fix_arrival_tick(self):
        goals = [(-60, 0, 0), (0, 0, 0), (60, 0, 0)]
        feet = [goals[0]] * 60 + [(-40, 0, 0)] * 40 + [goals[1]]
        feet += [(20, 0, 0)] * 60 + [goals[2]]
        self.assertEqual(path_error(feet, goals),
                         "waypoint 3 has no feet sample within its tick budget")

    def test_archived_stationary_routes_fail_even_if_summary_claims_reach(self):
        if ARCHIVE is None:
            self.skipTest("supply --archived-stall and --stairs to read real physical evidence")
        summary, track = load_stairs(ARCHIVE)
        self.assertEqual([(row["stair"], row["direction"]) for row in summary], ROUTES)
        self.assertEqual([row["ticks"] for row in summary], [62] * 8)
        self.assertTrue(all(row["reached"] is False for row in summary))
        self.assertEqual({i: (len(feet), len(set(feet))) for i, feet in track.items()},
                         {i: (62, 1) for i in range(8)})
        # Alter only the in-memory status, to check rejection of a false success claim.
        claims = [dict(row, reached=True) for row in summary]
        self.assertEqual(stair_errors(claims, track, COURSES), [
            f"stair {stair} {direction}: no horizontal travel beyond 4.5 cm"
            for stair, direction in ROUTES
        ])
        claims[0]["ticks"] -= 1
        claims[6], claims[7] = claims[7], claims[6]
        errors = stair_errors(claims, track, COURSES)
        self.assertIn("stair 1 up: summary ticks disagree with the feet records", errors)
        self.assertIn("stair 4 up: summary is out of order or has the wrong method", errors)
        self.assertIn("unreal-flat.txt: missing file", audit(ARCHIVE, COURSES))


ARCHIVE = None
COURSES = None


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--capture", type=Path)
    mode.add_argument("--archived-stall", type=Path)
    parser.add_argument("--stairs", type=Path)
    args, unittest_args = parser.parse_known_args()
    if bool(args.stairs) != bool(args.capture or args.archived_stall):
        parser.error("supply --stairs with either --capture or --archived-stall")
    if args.stairs:
        COURSES = paths(args.stairs.read_text(encoding="utf-8-sig"))
    if args.capture:
        try:
            errors = audit(args.capture, COURSES)
        except (ValueError, OSError) as exc:
            parser.exit(1, f"Unreal walk trace audit rejected: {exc}\n")
        if errors:
            parser.exit(1, "\n".join(errors) + "\n")
        print("Flat control and all eight stair traces met the offline evidence checks.")
    else:
        ARCHIVE = args.archived_stall
        unittest.main(argv=[__file__, *unittest_args])
