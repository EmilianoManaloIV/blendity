# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare joined Auto Colliders captures. See tests/ac123/routes/README.md."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import sys

RUNTIMES = ("local", "jolt", "unity", "godot", "unreal", "blender")
DOORS = ["blocked", "caution", "clear"] * 2
BUILDINGS = ("building", "building-p10", "building-wide")


def unique(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError("duplicate key " + key)
        result[key] = value
    return result


def read(path):
    return json.loads(path.read_bytes(), object_pairs_hook=unique)


def digest(value):
    return isinstance(value, str) and re.fullmatch("[0-9a-f]{64}", value)


def assess(name, record, revision, routes, probes, reference):
    issues, missing = [], []
    absent = object()

    def field(path):
        value = record
        for key in path.split("."):
            if not isinstance(value, dict):
                issues.append("invalid container for " + path)
                return absent
            if key not in value:
                missing.append("missing " + path)
                return absent
            value = value[key]
        return value

    def check(path, actual, expected):
        if actual is absent or expected is absent:
            return
        if type(actual) is not type(expected) or actual != expected:
            issues.append(path + " mismatch")

    def compare(group, expected):
        for key, value in expected.items():
            path = group + "." + key
            check(path, field(path), value)

    check("revision", field("revision"), revision)
    for key in ("version", "log"):
        value = field(key)
        if value is not absent and (not isinstance(value, str) or not value.strip()):
            missing.append("empty " + key)
    compare("probes", probes)
    compare("door_present", dict(initial=True, edited=True, reopened=True,
                                 modified=True, removed=False, reconnected=False))
    changes = ("initial", "edited", "modified", "removed")
    pairs = [("reopened", "edited"), ("reconnected", "removed"),
             ("manual_after", "manual_before"), ("non_door_after", "non_door_before")]
    keys = changes + ("reopened", "reconnected", "manual_before", "manual_after",
                      "non_door_before", "non_door_after")
    if name == "local":
        pairs.append(("export", "edited"))
        keys += ("export",)
    values = {}
    for key in keys:
        path = "snapshots." + key
        value = field(path)
        values[key] = value
        if value is not absent and not digest(value):
            issues.append("invalid digest for " + path)
        if name != "local":
            check(path, value, reference.get(key, absent))
    distinct = [values[k] for k in changes if digest(values[k])]
    if len(set(distinct)) != len(distinct):
        issues.append("edit, modifier or removal did not change shapes")
    for after, before in pairs:
        check(after, values[after], values[before])

    if name == "local":
        compare("routes", routes)
        check("doors", field("doors"), DOORS)
        rows = {}
        for phase in ("cold", "cached", "cancelled", "edited", "undo", "reopened"):
            row = field("instances." + phase)
            if row is absent:
                continue
            if not isinstance(row, list) or len(row) != 100 or not all(map(digest, row)):
                issues.append("invalid instance hashes for " + phase)
                continue
            rows[phase] = row
        for phase in ("cached", "cancelled", "undo"):
            check(phase, rows.get(phase, absent), rows.get("cold", absent))
        check("reopened instances", rows.get("reopened", absent), rows.get("edited", absent))
        if "cold" in rows and "edited" in rows:
            changed = [i for i in range(100) if rows["cold"][i] != rows["edited"][i]]
            check("changed instances", changed, [37])
    elif name != "blender":
        compare("player", {"building": "reached", "building-p10": "reached",
                           "building-wide": "reached", "table": "blocked"})
        check("triggers", field("triggers"), ["enter", "exit"])
    return {"status": "fail" if issues else "unverified" if missing else "pass",
            "issues": issues + missing}


def evaluate(revision, cases, observations):
    routes = {key: [p["state"] for p in cases[key]["paths"]] for key in BUILDINGS}
    # A point inside the narrow jamb must become empty after the edit.
    probes = {key: "0" * len(cases[key]["voids"]) + "1" * len(cases[key]["solids"])
              + ("0" if key == "building-wide" else "1") for key in BUILDINGS}
    reference = observations.get("local", {}).get("snapshots", {})
    results = {}
    for name in RUNTIMES:
        record = observations.get(name, {})
        if not record:
            results[name] = {"status": "unverified", "issues": ["no capture"]}
        else:
            results[name] = assess(name, record, revision, routes, probes, reference)
    if results["local"]["status"] != "pass":
        for row in results.values():
            if row["status"] == "pass":
                row.update(status="unverified", issues=["local reference did not pass"])
    return {"revision": revision, "results": results}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--revision", required=True)
    parser.add_argument("--fixtures", required=True, type=Path)
    parser.add_argument("--observations", type=Path)
    args = parser.parse_args()
    try:
        if not re.fullmatch("[0-9a-f]{40}", args.revision):
            raise ValueError("expected full joined commit SHA")
        import fixtures  # 0933 canonical inputs and independent answers
        for name, payload in fixtures.files().items():
            if (args.fixtures / name).read_bytes() != payload:
                raise ValueError("fixture drift in " + name)
        manifest = args.fixtures / "manifest.json"
        if read(manifest)["schema"] != "ac123-fixtures/v1":
            raise ValueError("unsupported fixture schema")
        fingerprint = hashlib.sha256(manifest.read_bytes()).hexdigest()
        cases = read(args.fixtures / "expectations.json")
        captures = read(args.observations) if args.observations else {}
        if captures and captures.pop("manifest_sha256") != fingerprint:
            raise ValueError("different fixture manifest")
        report = evaluate(args.revision, cases, captures)
        report["manifest_sha256"] = fingerprint
    except (ImportError, AttributeError, OSError, TypeError, KeyError, ValueError) as exc:
        print("invalid replay input:", exc, file=sys.stderr)
        return 1
    print(json.dumps(report, indent=2))
    states = {row["status"] for row in report["results"].values()}
    return 1 if "fail" in states else 2 if "unverified" in states else 0


if __name__ == "__main__":
    sys.exit(main())
