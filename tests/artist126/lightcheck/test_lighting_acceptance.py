# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise the public lighting acceptance CLI on disposable evidence bundles."""

from copy import deepcopy
from hashlib import sha256
from itertools import product
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


TEST_DIRECTORY = Path(__file__).resolve().parent
CHECKER = TEST_DIRECTORY.parents[2] / "tools" / "artist126" / "lightcheck" / "check.py"
ROUTES = (
    "unity/built-in", "unity/urp", "unity/hdrp",
    "unity/vrchat-compatible", "unity/vrchat-missing", "unity/vrchat-mismatched",
    "unreal/static", "unreal/dynamic",
    "godot/forward-plus", "godot/mobile", "godot/compatibility",
    "blender/cycles", "blender/eevee",
)
POLICIES = ("hybrid", "blendity", "engine")
TRACES = {
    "smart-automatic": [
        ["cheap-edit", "updated"], ["expensive-edit", "queued"],
        ["editing-stopped", "rebuilt"], ["full-scene", "prompted"],
        ["cancel", "retained"],
    ],
    "fully-automatic": [
        # BakeQueue::next defers affected work until the drag ends, even in Automatic.
        ["cheap-edit", "updated"], ["expensive-edit", "queued"],
        ["editing-stopped", "rebuilt"], ["full-scene", "rebuilt"],
    ],
    "manual": [
        ["cheap-edit", "outdated"], ["expensive-edit", "outdated"],
        ["editing-stopped", "outdated"], ["bake-changes", "rebuilt"],
    ],
}
CHECKPOINTS = (
    "before", "partial_import", "stale_import", "mismatched_import",
    "undo", "reconnect", "reopen", "override",
)
EXPECTED_KEYS = set(product(ROUTES, POLICIES, TRACES, ("solo", "joined")))
MISSING_PACKAGE_ROUTES = {"unity/vrchat-missing", "unity/vrchat-mismatched"}
JOINED_PEERS = ("unity/urp", "unreal/static", "godot/forward-plus", "blender/cycles")


def run_checker(argument):
    return subprocess.run(
        [sys.executable, "-B", str(CHECKER), str(argument)],
        encoding="utf-8", capture_output=True, check=False,
    )


def ppm(rgb):
    return b"P6\n2 1\n255\n" + bytes(rgb)


class Bundle:
    def __init__(self, directory):
        self.root = Path(directory)
        self.report = {
            "version": 1, "kind": "synthetic", "revision": "a" * 40,
            "build_sha256": "b" * 64, "hardware": "unit fixture",
            "fixture": self.file("room.json", b'{"purpose":"unit test"}'),
            "operator": "fixture writer", "cases": [],
        }

    def file(self, relative, data):
        path = self.root / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
        return {"path": relative, "sha256": sha256(data).hexdigest()}

    def fallback_log(self, capture, kind):
        trace = f"capture_id={capture}\nfallback={kind}\nfallback confirmed in receiver trace\n"
        return self.file(f"{capture}/fallback.txt", trace.encode())

    def case(self, route="unity/urp", policy="hybrid", schedule="smart-automatic", mode="solo"):
        capture = f"case-{len(self.report['cases']) + 1}"
        package_blocked = route in MISSING_PACKAGE_ROUTES
        # Engine policy always requests a destination rebuild for a capable receiver.
        selected_policy = "blendity" if policy == "engine" else "engine"
        status = {
            "hybrid": ("Applied", "transfer"),
            "blendity": ("Applied", "transfer"),
            "engine": ("Needs Local Bake", "rebuild"),
        }
        if package_blocked:
            status = dict.fromkeys(POLICIES, ("Missing Package", "none"))
        displayed, action = status[policy]
        override_display, override_action = status[selected_policy]
        destination = route.split("/")[0]
        peers = [
            route if peer.startswith(destination + "/") else peer for peer in JOINED_PEERS
        ] if mode == "joined" else [route]
        packages = {
            "unity/vrchat-compatible": "Light Volumes compatible test version",
            "unity/vrchat-missing": "Light Volumes absent",
            "unity/vrchat-mismatched": "Light Volumes incompatible test version",
        }
        row = {
            "route": route, "policy": policy, "schedule": schedule, "mode": mode,
            "outcome": "unsupported" if package_blocked else "passed",
            "receiver_version": "unit fixture", "receiver_build_sha256": "c" * 64,
            "packages": packages.get(route, "unit fixture"),
            "capture_id": capture, "peers": peers, "slow_peer": peers[-1] if mode == "joined" else None,
            "log": self.file(f"{capture}/trace.txt", f"capture_id={capture}\nfixture trace".encode()),
            "review": {"by": "fixture reviewer", "result": "approved", "notes": "trace line 2"},
            "capabilities": {
                "native": True, "compatible_data": True, "can_rebuild": True,
                "package_missing": package_blocked,
            },
            "status": displayed, "action": action, "native_created": not package_blocked,
            "override": {"effective": True, "writes": False},
            "policy_override": {
                "selected": selected_policy, "effective": selected_policy,
                "status": override_display, "action": override_action, "reset": policy,
            },
            "reopened_settings": {"policy": policy, "schedule": schedule},
            "schedule_trace": deepcopy(TRACES[schedule]),
            "protected_bake": {
                name: self.file(f"{capture}/bake/{name}.bin", b"known working bake")
                for name in CHECKPOINTS
            },
        }
        self.report["cases"].append(row)
        if package_blocked:
            row["fallback"] = {
                "kind": "prior-bake", "notes": "package rejected and prior bake retained",
                "log": self.fallback_log(capture, "prior-bake"),
            }
            return row
        row["probe"] = {
            "position_before": [0, 1, 0], "position_moved": [2, 1, 0],
            "bounds_before": [-2, 0, -2, 2, 3, 2], "bounds_moved": [0, 0, -2, 4, 3, 2],
            "irradiance_before": [0.25, 1, 0.5], "irradiance_moved": [1, 1, 0.75],
        }
        planes = {
            "owner": 17, "mesh_revision": 7, "uv_set": 1,
            "linear_rgb": [8, 2, 0.5], "direction": [0, 1, 0],
            "shadowmask": [0.125, 0.375, 0.625, 0.875],
        }
        row["atlas"] = {
            "before": dict(deepcopy(planes), atlas_revision=3, page=0, st=[0.5, 0.5, 0.25, 0]),
            "repacked": dict(deepcopy(planes), atlas_revision=4, page=1, st=[0.5, 0.5, 0, 0.25]),
        }
        # Include whitespace and '#' as initial raster bytes.
        room = [10, 51, 96, 40, 64, 102]
        moved = [35, 68, 100, 42, 80, 120]
        flat = [32] * 6
        pixels = {"room": room, "moved": moved, "flat": flat, "clean_room": room, "clean_moved": moved}
        row["frames"] = {
            name: {
                "file": self.file(f"{capture}/{name}.ppm", ppm(rgb)),
                "camera": "room", "exposure": 0, "color_transform": "linear",
                "lighting": "initial" if name in ("room", "flat", "clean_room") else "moved",
            }
            for name, rgb in pixels.items()
        }
        return row

    def run(self):
        path = self.root / "report.json"
        path.write_text(json.dumps(self.report), encoding="utf-8")
        return run_checker(path)


class LightingAcceptanceTest(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory(dir=TEST_DIRECTORY)
        self.addCleanup(scratch.cleanup)
        self.bundle = Bundle(scratch.name)

    def assert_result(self, expected, message, *, error=False):
        result = self.bundle.run()
        self.assertEqual(result.returncode, expected, result.stdout + result.stderr)
        self.assertIn(message, result.stderr if error else result.stdout)
        return result

    def test_matrix_covers_every_approved_route_and_setting(self):
        result = run_checker("--matrix")
        self.assertEqual(result.returncode, 0, result.stderr)
        header, *keys = result.stdout.splitlines()
        self.assertEqual(header, "route\tpolicy\tschedule\tmode")
        self.assertEqual(len(keys), 234)
        self.assertEqual({tuple(key.split("\t")) for key in keys}, EXPECTED_KEYS)

    def test_complete_fixture_validates_without_claiming_live_acceptance(self):
        for key in sorted(EXPECTED_KEYS):
            self.bundle.case(*key)
        totals = "198 passed, 36 unsupported, 0 failed, 0 blocked, 0 missing"
        result = self.assert_result(1, totals)
        self.assertIn("Synthetic evidence cannot establish live acceptance.", result.stdout)
        # Exercise the success exit for the live schema inside this temporary
        # directory. The generated evidence does not verify any renderer.
        self.bundle.report["kind"] = "live"
        self.assert_result(0, totals)

    def test_missing_and_duplicate_coverage(self):
        row = self.bundle.case()
        self.assert_result(1, "1 passed, 0 unsupported, 0 failed, 0 blocked, 233 missing")
        self.bundle.report["cases"].append(row)
        self.assert_result(2, "duplicate matrix row", error=True)

    def test_evidence_paths_and_capture_ids_must_be_unique_and_traceable(self):
        row = self.bundle.case()
        other = self.bundle.case("unity/hdrp")
        capture_id = other["capture_id"]
        other["capture_id"] = row["capture_id"]
        self.assert_result(2, "duplicate capture ID", error=True)
        other["capture_id"] = capture_id
        row["log"]["path"] = "../outside.txt"
        self.assert_result(2, "use a relative path within the bundle", error=True)

    def test_joined_coverage_requires_all_four_destinations(self):
        row = self.bundle.case(mode="joined")
        row["peers"][1] = "unity/hdrp"
        self.assert_result(2, "joined capture must contain all four destinations", error=True)

    def test_frames_must_differ_from_controls_and_match_clean_import(self):
        row = self.bundle.case()
        for reference, comparison, diagnostic in (
            ("room", "flat", "lighting versus flat control"),
            ("room", "moved", "response to moved light"),
            ("flat", "clean_room", "initial render versus clean import"),
            ("flat", "clean_moved", "moved render versus clean import"),
        ):
            with self.subTest(comparison=comparison):
                original = deepcopy(row["frames"][comparison]["file"])
                source = self.bundle.root / row["frames"][reference]["file"]["path"]
                original_pixels = (self.bundle.root / original["path"]).read_bytes()
                row["frames"][comparison]["file"] = self.bundle.file(original["path"], source.read_bytes())
                self.assert_result(1, diagnostic)
                self.bundle.file(original["path"], original_pixels)
                row["frames"][comparison]["file"] = original

    def test_moved_frame_and_matching_clean_reference_cannot_both_be_flat(self):
        row = self.bundle.case()
        flat = (self.bundle.root / row["frames"]["flat"]["file"]["path"]).read_bytes()
        for name in ("moved", "clean_moved"):
            row["frames"][name]["file"] = self.bundle.file(f"{name}.ppm", flat)
        self.assert_result(1, "moved lighting versus flat control")

    def test_invalid_or_unmatched_frame_does_not_count(self):
        row = self.bundle.case()
        row["frames"]["clean_moved"]["camera"] = "other camera"
        self.assert_result(2, "frame settings or dimensions do not match", error=True)
        row["frames"]["clean_moved"]["camera"] = "room"
        row["frames"]["room"]["file"] = self.bundle.file("truncated.ppm", ppm([35, 20, 20]))
        self.assert_result(2, "wrong PPM raster length", error=True)

    def test_stale_import_or_reopen_must_retain_last_working_bake(self):
        row = self.bundle.case()
        for checkpoint in CHECKPOINTS[1:]:
            with self.subTest(checkpoint=checkpoint):
                original = row["protected_bake"][checkpoint]
                row["protected_bake"][checkpoint] = self.bundle.file("new-bake.bin", b"mutated bake")
                self.assert_result(1, "previous bake changed after a protection checkpoint")
                row["protected_bake"][checkpoint] = original
        row["protected_bake"]["reconnect"] = row["protected_bake"]["undo"]
        self.assert_result(2, "protected bake reconnect: capture file reused", error=True)

    def test_checkpoint_cannot_be_reused_in_another_case(self):
        first = self.bundle.case()
        other = self.bundle.case("unity/hdrp")
        other["protected_bake"]["reopen"] = first["protected_bake"]["reopen"]
        self.assert_result(2, "protected bake reopen: capture file reused", error=True)

    def test_automatic_queues_expensive_work_until_release(self):
        row = self.bundle.case(schedule="fully-automatic")
        self.assert_result(1, "1 passed, 0 unsupported, 0 failed")
        for index, premature in ((1, "rebuilt"), (2, "current"), (3, "prompted")):
            with self.subTest(event=row["schedule_trace"][index][0]):
                row["schedule_trace"][index][1] = premature
                self.assert_result(1, "bake schedule did not follow the selected policy")
                row["schedule_trace"] = deepcopy(TRACES["fully-automatic"])

    def test_native_guidance_and_metadata_follow_each_object_policy(self):
        local = ("Needs Local Bake", "none")
        source = ("Needs Source Bake", "source-bake")
        metadata = ("Metadata Only", "none")
        guidance = {"hybrid": local, "engine": local, "blendity": source}
        choices = [(project, selected) for project in POLICIES for selected in POLICIES
                   if project != selected]
        for (project, selected), native in product(choices, (True, False)):
            # Keep the matrix key unique for each object policy and support pair.
            route = ROUTES[POLICIES.index(selected)]
            row = self.bundle.case(route, policy=project, mode="solo" if native else "joined")
            row["capabilities"].update(native=native, compatible_data=False, can_rebuild=False)
            status, action = guidance[project] if native else metadata
            row.update(outcome="unsupported", native_created=native, status=status, action=action)
            status, action = guidance[selected] if native else metadata
            row["policy_override"].update(selected=selected, effective=selected, status=status, action=action)
            for field in ("probe", "atlas", "frames"):
                del row[field]
            kind = "native-editable" if native else "prior-bake"
            row["fallback"] = {
                "kind": kind, "notes": "fallback trace", "log": self.bundle.fallback_log(row["capture_id"], kind),
            }
        self.assert_result(1, "0 passed, 12 unsupported, 0 failed")
        for row in self.bundle.report["cases"]:
            if row["capabilities"]["native"]:
                row["policy_override"]["status"] = "Metadata Only"
        result = self.assert_result(1, "0 passed, 6 unsupported, 6 failed")
        self.assertEqual(result.stdout.count("per-object ownership override or reset did not follow policy"), 6)

    def test_guidance_cannot_pass_as_a_completed_bake(self):
        for policy, status, action in (
            ("blendity", "Needs Source Bake", "source-bake"),
            ("engine", "Needs Local Bake", "none"),
        ):
            row = self.bundle.case(policy=policy)
            row["capabilities"].update(compatible_data=False, can_rebuild=False)
            row.update(status=status, action=action)
            row["policy_override"].update(
                status="Needs Local Bake" if policy == "blendity" else "Needs Source Bake",
                action="none" if policy == "blendity" else "source-bake",
            )
        result = self.assert_result(1, "0 passed, 0 unsupported, 2 failed")
        self.assertEqual(result.stdout.count("passing route requires applied lighting or a local rebuild"), 2)
        self.bundle.report["cases"][1]["action"] = "rebuild"
        self.assert_result(1, "expected normalized Needs Local Bake and action none")

    def test_package_precedence_also_blocks_object_work(self):
        row = self.bundle.case("unity/vrchat-mismatched", policy="engine")
        self.assert_result(1, "0 passed, 1 unsupported, 0 failed")
        row["policy_override"].update(status="Applied", action="transfer")
        self.assert_result(1, "per-object ownership override or reset did not follow policy")

    def test_manual_schedule_and_reopened_settings(self):
        row = self.bundle.case(policy="engine", schedule="manual")
        row["schedule_trace"][1][1] = "rebuilt"
        self.assert_result(1, "bake schedule did not follow the selected policy")
        row["schedule_trace"][1][1] = "outdated"
        row["reopened_settings"]["schedule"] = "smart-automatic"
        self.assert_result(1, "policy or schedule changed after reopen")

    def test_rebuild_requires_retained_override_and_matching_normalized_status(self):
        row = self.bundle.case(policy="engine")
        row["status"] = "Applied"
        row["override"]["writes"] = True
        row["policy_override"]["reset"] = "blendity"
        # The diagnostic names the normalized status because receiver wording varies.
        result = self.assert_result(1, "expected normalized Needs Local Bake and action rebuild")
        self.assertIn("local override was ineffective or received writes", result.stdout)
        self.assertIn("per-object ownership override or reset did not follow policy", result.stdout)

    def test_old_atlas_or_unchanged_irradiance_is_failed(self):
        row = self.bundle.case()
        row["atlas"]["repacked"]["atlas_revision"] = 3
        row["atlas"]["repacked"]["linear_rgb"] = [1, 0.5, 0.25]
        row["probe"]["irradiance_moved"] = row["probe"]["irradiance_before"]
        result = self.assert_result(1, "destination atlas, HDR, direction or shadowmask readback is wrong")
        self.assertIn("destination probe position, influence bounds or irradiance is wrong", result.stdout)

    def test_trace_hash_and_independent_review_are_required(self):
        row = self.bundle.case()
        row["review"]["by"] = "FIXTURE WRITER"
        self.assert_result(2, "reviewer must be independent of the operator", error=True)
        row["review"]["by"] = "fixture reviewer"
        row["review"]["result"] = "rejected"
        self.assert_result(1, "independent reviewer rejected the capture")
        (self.bundle.root / row["log"]["path"]).write_bytes(b"changed log")
        self.assert_result(2, "SHA-256 mismatch", error=True)

    def test_header_only_capture_log_does_not_count(self):
        row = self.bundle.case()
        row["log"] = self.bundle.file("header-only.txt", f'capture_id={row["capture_id"]}\n'.encode())
        self.assert_result(2, "capture log: missing trace body", error=True)

    def test_fallback_log_must_identify_case_and_kind(self):
        row = self.bundle.case("unity/vrchat-missing")
        row["fallback"]["log"] = self.bundle.fallback_log("other-case", "prior-bake")
        self.assert_result(2, "fallback log: first line must identify the case", error=True)
        row["fallback"]["log"] = self.bundle.fallback_log(row["capture_id"], "native-editable")
        self.assert_result(2, "fallback log: second line must identify the fallback", error=True)

    def test_missing_package_cannot_claim_a_local_bake_fallback(self):
        row = self.bundle.case("unity/vrchat-missing")
        row["fallback"].update(
            kind="local-bake", log=self.bundle.fallback_log(row["capture_id"], "local-bake"),
        )
        self.assert_result(1, "fallback is incompatible with observed capability or package state")

    def test_receiver_without_rebuild_support_cannot_claim_a_local_bake_fallback(self):
        row = self.bundle.case("godot/mobile", policy="blendity")
        row["capabilities"].update(compatible_data=False, can_rebuild=False)
        # Native-only support gives source guidance under Blendity and local guidance under Engine.
        row.update(outcome="unsupported", status="Needs Source Bake", action="source-bake")
        row["policy_override"].update(status="Needs Local Bake", action="none")
        for field in ("probe", "atlas", "frames"):
            del row[field]
        row["fallback"] = {
            "kind": "local-bake", "notes": "destination claims a local bake",
            "log": self.bundle.fallback_log(row["capture_id"], "local-bake"),
        }
        self.assert_result(1, "fallback is incompatible with observed capability or package state")

    def test_mismatched_package_failed_and_blocked_are_distinct(self):
        self.bundle.case("unity/vrchat-mismatched")
        passthrough = {
            "route", "policy", "schedule", "mode", "receiver_version", "receiver_build_sha256",
            "packages", "capture_id", "peers", "slow_peer", "log", "review",
        }
        for route, outcome, reason in (
            ("unreal/dynamic", "failed", "displayed light did not move"),
            ("godot/mobile", "blocked", "receiver build allocated, renderer unavailable"),
        ):
            row = self.bundle.case(route)
            self.bundle.report["cases"][-1] = {key: row[key] for key in passthrough}
            self.bundle.report["cases"][-1].update(outcome=outcome, reason=reason)
        self.assert_result(1, "0 passed, 1 unsupported, 1 failed, 1 blocked, 231 missing")


if __name__ == "__main__":
    unittest.main()
