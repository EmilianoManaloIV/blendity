# SPDX-License-Identifier: GPL-2.0-or-later
"""Validate evidence for 1248. Run with --plan for the capture template."""
import argparse
from itertools import product
import json
import math
from pathlib import Path
import re
from statistics import median

from fixture import MINIMUM_TICKS, PLAYER, RECEIVERS, STAGES, cases, stair_cases

SCHEMA = "artist126-walk-v1"
REVISION = re.compile(r"[0-9a-f]{40}")
TOLERANCE_M = 0.001
# Keep half-integer medians exact in binary64.
MAX_TIMING_NS = 2**52


def text_value(value):
    return isinstance(value, str) and bool(value.strip())


def finite(value):
    return type(value) is int or (type(value) is float and math.isfinite(value))


def positive_int(value):
    return type(value) is int and 0 < value < 2**64


MEASUREMENTS = {
    "positive integer": positive_int,
    "support gap": lambda value: finite(value) and 0 <= value <= PLAYER["snap_down_m"],
    "clearance": lambda value: finite(value) and value >= PLAYER["height_m"],
    "timing samples": lambda value: (
        isinstance(value, list) and len(value) >= 3
        and all(positive_int(sample) and sample <= MAX_TIMING_NS for sample in value)
    ),
}


def connection_set(receiver, stage):
    return [receiver] if stage in ("solo", "clean_import") else list(RECEIVERS)


def plan():
    return {
        "schema": SCHEMA, "provenance": None, "revision": None, "run": None,
        "captures": [
            {
                "receiver": receiver, "stage": stage, "revision": None, "run": None,
                "provenance": None, "version": None, "evidence": None,
                "connected_receivers": None,
                "setup_evidence": None, "final_inventory_sha256": None,
                "rows": [
                    {"id": case, "evidence": None, **dict.fromkeys(fields)}
                    for case, fields in cases(receiver).items()
                ],
            }
            for receiver in RECEIVERS for stage in STAGES
        ],
    }


def pairs_without_duplicates(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f"duplicate JSON key {key}")
        result[key] = value
    return result


def invalid_constant(value):
    raise ValueError(f"invalid JSON constant {value}")


def exact(actual, expected):
    if isinstance(expected, dict):
        return (isinstance(actual, dict) and actual.keys() == expected.keys()
                and all(exact(actual[key], value) for key, value in expected.items()))
    if isinstance(expected, list):
        return (isinstance(actual, list) and len(actual) == len(expected)
                and all(exact(value, ref) for value, ref in zip(actual, expected)))
    return type(actual) is type(expected) and actual == expected


def position_matches(actual, expected):
    if not isinstance(actual, list) or len(actual) != 3:
        return False
    # Bound each coordinate before arithmetic so giant JSON integers fail normally.
    return all(finite(value) and ref - TOLERANCE_M <= value <= ref + TOLERANCE_M
               for value, ref in zip(actual, expected))


def field_matches(name, actual, expected):
    if name == "player" and isinstance(actual, dict):
        speed = actual.get("speed_m_s")
        if finite(speed) and speed == expected["speed_m_s"]:
            actual = {**actual, "speed_m_s": expected["speed_m_s"]}
    if name.endswith("_m") and isinstance(expected, list):
        return position_matches(actual, expected)
    if isinstance(expected, str) and expected in MEASUREMENTS:
        return MEASUREMENTS[expected](actual)
    return exact(actual, expected)


def check_rows(rows, expected_cases, label, issues):
    seen = {}
    if not isinstance(rows, list):
        issues.append(f"{label}: missing rows array")
        return seen
    for row in rows:
        if not isinstance(row, dict) or not text_value(row.get("id")):
            issues.append(f"{label}: row missing case ID")
            continue
        case = row["id"]
        prefix = f"{label}/{case}"
        if case in seen or case not in expected_cases:
            issues.append(f"{prefix}: duplicate or unknown case")
            continue
        seen[case] = row
        expected_fields = expected_cases[case]
        if row.keys() != expected_fields.keys() | {"id", "evidence"}:
            issues.append(f"{prefix}: missing or unexpected fields")
        if not text_value(row.get("evidence")):
            issues.append(f"{prefix}: missing evidence reference")
        for key, expected in expected_fields.items():
            if not field_matches(key, row.get(key), expected):
                issues.append(f"{prefix}: {key} invalid or differs from fixture")
        if "ticks" in expected_fields and positive_int(row.get("ticks")):
            minimum = MINIMUM_TICKS[case.split("/")[1]]
            if row["ticks"] < minimum:
                issues.append(f"{prefix}: ticks below minimum {minimum}")
        if case.startswith("lifecycle/") and row.get("source_before") != row.get("receiver_before"):
            issues.append(f"{prefix}: starting source and receiver counts differ")
    for case in expected_cases.keys() - seen.keys():
        issues.append(f"{label}/{case}: missing case")
    return seen


def check_capture(capture, key, provenance, revision, run, issues):
    receiver, stage = key
    label = "/".join(key)
    for field, expected in (("revision", revision), ("run", run), ("provenance", provenance),
                            ("connected_receivers", connection_set(receiver, stage))):
        if not exact(capture.get(field), expected):
            issues.append(f"{label}: {field} differs from the capture envelope")
    for field in ("version", "evidence", "setup_evidence"):
        if not text_value(capture.get(field)):
            issues.append(f"{label}: missing {field}")
    sha = capture.get("final_inventory_sha256")
    if not isinstance(sha, str) or re.fullmatch(r"[0-9a-f]{64}", sha) is None:
        issues.append(f"{label}: invalid final inventory digest")
    return check_rows(capture.get("rows"), cases(receiver), label, issues)


def comparisons(captures, issues):
    for receiver in RECEIVERS:
        entries = [captures.get((receiver, stage)) for stage in STAGES]
        if not all(entries):
            continue
        baseline = entries[0]
        for stage, entry in zip(STAGES[1:], entries[1:]):
            for key in ("final_inventory_sha256", "version"):
                if baseline.get(key) != entry.get(key):
                    issues.append(f"{receiver}/{stage}: {key} differs from solo")


def compare_stair_counts(rows, issues):
    # Use fixture order so a shuffled capture still compares against solo ascent.
    counts = {}
    for receiver, stage in product(RECEIVERS, STAGES):
        observations = rows.get((receiver, stage), {})
        for case, _ in stair_cases(receiver == "blender"):
            count = observations.get(case, {}).get("owned_count")
            if not positive_int(count):
                continue
            fit = case.rsplit("/", 1)[0] if receiver != "blender" else case
            label = f"{receiver}/{stage}/{case}"
            reference, expected = counts.setdefault((receiver, fit), (label, count))
            if count != expected:
                issues.append(f"{label}: owned_count {count} differs from {reference} ({expected})")


def timing_statistics(samples):
    ordered = sorted(samples)
    count = len(ordered)
    return {
        "sample_count": count,
        "median": median(ordered),
        "p95": ordered[(95 * count + 99) // 100 - 1],
        "worst": ordered[-1],
    }


def measure(rows):
    result = []
    for (receiver, stage), observations in rows.items():
        for case, row in observations.items():
            if "physics_step_ns" not in row:
                continue
            measurement = {"receiver": receiver, "stage": stage, "case": case}
            for field in ("owned_count", "ticks", "support_gap_m", "overhead_clearance_m"):
                if field in row:
                    measurement[field] = row[field]
            measurement["physics_step_ns"] = timing_statistics(row["physics_step_ns"])
            result.append(measurement)
    return result


def evaluate(data, pinned_revision=None, pinned_run=None):
    if not isinstance(data, dict) or data.get("schema") != SCHEMA:
        return {"status": "failed", "issues": ["invalid schema"], "measurements": []}

    issues = []
    captures, rows = {}, {}
    provenance, revision, run = (data.get(key) for key in ("provenance", "revision", "run"))
    if not isinstance(revision, str) or REVISION.fullmatch(revision) is None:
        issues.append("revision must be a full lowercase Git SHA")
    if pinned_revision is not None and revision != pinned_revision:
        issues.append("capture revision differs from requested revision")
    if not text_value(run):
        issues.append("missing run ID")
    if pinned_run is not None and run != pinned_run:
        issues.append("capture run differs from requested run")
    if provenance == "live" and (pinned_revision is None or pinned_run is None):
        issues.append("live captures require --revision and --run")
    if provenance not in ("live", "fixture"):
        issues.append("provenance must be live or fixture")

    entries = data.get("captures")
    if not isinstance(entries, list):
        issues.append("missing captures array")
        entries = []
    for capture in entries:
        if not isinstance(capture, dict):
            issues.append("invalid capture")
            continue
        receiver, stage = capture.get("receiver"), capture.get("stage")
        if receiver not in RECEIVERS or stage not in STAGES:
            issues.append("unknown receiver or stage")
            continue
        key = receiver, stage
        if key in captures:
            issues.append(f"{receiver}/{stage}: duplicate capture")
            continue
        captures[key] = capture
        rows[key] = check_capture(capture, key, provenance, revision, run, issues)

    for receiver in RECEIVERS:
        for stage in STAGES:
            if (receiver, stage) not in captures:
                issues.append(f"{receiver}/{stage}: missing capture")
    comparisons(captures, issues)
    compare_stair_counts(rows, issues)
    status = "failed" if issues else "passed" if provenance == "live" else "fixture"
    return {
        "status": status, "revision": revision if isinstance(revision, str) else None,
        "run": run if isinstance(run, str) else None, "issues": sorted(issues),
        "measurements": [] if issues else measure(rows),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    inputs = parser.add_mutually_exclusive_group(required=True)
    inputs.add_argument("--plan", action="store_true")
    inputs.add_argument("capture", nargs="?", type=Path)
    parser.add_argument("--revision", help="expected joined Git revision")
    parser.add_argument("--run", help="expected run ID")
    args = parser.parse_args()
    if args.plan:
        output, exit_code = plan(), 0
    else:
        try:
            data = json.loads(args.capture.read_bytes(), object_pairs_hook=pairs_without_duplicates,
                              parse_constant=invalid_constant)
            output = evaluate(data, args.revision, args.run)
        except (OSError, ValueError, RecursionError) as error:
            output = {"status": "failed", "issues": [str(error)], "measurements": []}
        exit_code = 0 if output["status"] == "passed" else 1
    print(json.dumps(output, indent=2, allow_nan=False))
    return exit_code


if __name__ == "__main__":
    raise SystemExit(main())
