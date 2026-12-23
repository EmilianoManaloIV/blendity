"""Reconcile reviewed Hub observations. Never launch an editor or install a package."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import sys

BASE = "439a18a37aaf1b1869e652c4be4fb89f9c56d363"
SCENES = ("Northlight", "Freight", "Festival", "Mansion", "Mixed", "Outdoor landscape",
          "Night city", "Underwater", "Character studio", "VR environment")
PROFILES = {
    "Unity": ("Built-in", "URP", "HDRP"),
    "Unreal": ("Lumen", "Static lighting", "Path tracing"),
    "Godot": ("Forward+", "Mobile", "Compatibility"),
    "Blender": ("EEVEE", "Cycles"),
}
PACKAGES = ("full", "lightweight", "upm", "unitypackage", "unreal", "godot", "blender")
INPUTS = ["1123", "1124", *map(str, range(1130, 1141))]


def inventory():
    for source in INPUTS:
        yield "input/" + source
    for system in ("windows-full", "windows-lightweight", "linux", "macOS"):
        for check in ("clean-build", "discovery-shards", "88-plus-new-editor-live-link",
                      "unit", "stress", "ci"):
            yield f"native/{system}/{check}"
    for check in ("sanitizers geometry volume-groups responsiveness baseline-124 "
                  "paired-performance large-worlds accessibility editor-journeys "
                  "docs-fragments guides stack independent-reviews unity-meta "
                  "clean-archive-bridges package-dependencies migration old-projects "
                  "interrupted-install inventory-restore shortcut-first-launch retained-installer "
                  "rollback no-critical-regressions").split():
        yield "gate/" + check
    for app, profiles in PROFILES.items():
        for feature in ("mixed-peers local-overrides recovery offline materials geometry "
                        "collision volumes animation return-edits file-io").split():
            yield f"feature/{app}/{feature}"
        for scene in SCENES:
            yield f"live/{scene}/{app}"
            for profile in profiles:
                yield f"profile/{scene}/{app}/{profile}"
        for profile in profiles:
            for route in "color direction mask dynamic native volume recapture partial stale cancel".split():
                yield f"bake/{app}/{profile}/{route}"


def template():
    rows = {}
    for key in inventory():
        row = dict(revision="", status="pending", observation="", report="", sha256="")
        if key.startswith("live/"):
            row.update(session="")
        if key.startswith("input/"):
            row.update(source="", author="", tester="", reviewer="")
        rows[key] = row
    return dict(revision="", packages={k: dict(revision="", report="", sha256="") for k in PACKAGES},
                rows=rows, critical=[], prepared_by="", signed_by="", reviewed_digest="")


def unique(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError("duplicate key " + key)
        result[key] = value
    return result


def label(value):
    return isinstance(value, str) and value.strip().casefold() not in {
        "", "-", "unknown", "pending", "none", "tbd", "n/a"}


def sha(value, size=40):
    return (isinstance(value, str) and re.fullmatch("[a-f0-9]{%d}" % size, value)
            and value != "0" * size)


def independent(*people):
    return all(map(label, people)) and len({p.strip().casefold() for p in people}) == len(people)


def evidence(root, row, cache):
    name = row.get("report")
    if not label(name) or not sha(row.get("sha256"), 64) or Path(name).anchor:
        return False
    if name in cache:
        return cache[name] == row["sha256"]
    path = (root / name).resolve()
    if not path.is_relative_to(root) or not path.is_file() or not path.stat().st_size:
        return False
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1048576), b""):
            digest.update(chunk)
    cache[name] = digest.hexdigest()
    return cache[name] == row["sha256"]


def validate_row(key, row, sessions):
    if not label(row.get("observation")):
        return "missing observation"
    if key.startswith("input/"):
        if not sha(row.get("source")) or row["source"] == BASE or not independent(
                row.get("author"), row.get("tester"), row.get("reviewer")):
            return "source or independent roles missing"
    if key.startswith("live/"):
        session = row.get("session")
        scene = key.split("/")[1]
        if not label(session) or sessions.setdefault(scene, session) != session:
            return "missing or inconsistent four-way run"
    if row.get("status") == "pass":
        return
    if (row.get("status") == "unavailable" and key.startswith(("profile/", "bake/"))
            and all(label(row.get(k)) for k in ("reason", "warning", "fallback", "approved_by"))):
        return
    return "requires pass or documented optional exception"


def qualify(data, root, revision):
    required = template()
    artifacts = set()
    errors, exceptions, sessions, cache, counts = {}, {}, {}, {}, {}
    if set(data) != set(required):
        errors["schema"] = "unexpected or missing top-level fields"
    if not sha(revision) or revision == BASE or data.get("revision") != revision:
        errors["revision"] = "pin the tested joined revision"
    if data.get("critical") != []:
        errors["critical"] = "missing declaration or unresolved critical issues"
    for section in ("packages", "rows"):
        actual = data.get(section)
        if not isinstance(actual, dict):
            errors[section] = "missing mapping"
            continue
        for extra in actual.keys() - required[section].keys():
            errors[section + "/" + extra] = "unexpected entry"
        for key in required[section]:
            item = actual.get(key)
            fields = set(required[section][key])
            if isinstance(item, dict) and item.get("status") == "unavailable":
                fields.update(("reason", "warning", "fallback", "approved_by"))
            if not isinstance(item, dict) or set(item) != fields or not evidence(root, item, cache):
                errors[key] = "incorrect fields, empty file or digest mismatch"
            elif section == "packages":
                if not sha(item.get("revision")) or item["revision"] == BASE:
                    errors[key] = "package revision required"
                elif key in ("full", "lightweight") and item["revision"] != revision:
                    errors[key] = "editor package differs from joined revision"
                elif item["sha256"] in artifacts:
                    errors[key] = "duplicate package"
                artifacts.add(item["sha256"])
            elif item.get("revision") != revision:
                errors[key] = "stale observation"
            elif problem := validate_row(key, item, sessions):
                errors[key] = problem
            elif item["status"] == "unavailable":
                exceptions[key] = item
            else:
                group = key.split("/")[0]
                counts[group] = counts.get(group, 0) + 1
    payload = {k: v for k, v in data.items() if k != "reviewed_digest"}
    digest = hashlib.sha256(json.dumps(payload, sort_keys=True, separators=(",", ":")).encode()).hexdigest()
    if data.get("reviewed_digest") != digest or not independent(data.get("prepared_by"), data.get("signed_by")):
        errors["signoff"] = "independent review of current digest required"
    return dict(status="blocked" if errors else "qualified", revision=data.get("revision"),
                packages=data.get("packages"), digest=digest, errors=errors, passes=counts,
                exceptions=exceptions, index=data)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--template", action="store_true")
    parser.add_argument("candidate", type=Path, nargs="?")
    parser.add_argument("--revision")
    args = parser.parse_args()
    if args.template:
        if args.candidate or args.revision:
            parser.error("template takes no candidate")
        print(json.dumps(template(), indent=2))
        return 0
    if not args.candidate or not args.revision:
        parser.error("candidate and --revision are required")
    try:
        data = json.loads(args.candidate.read_bytes(), object_pairs_hook=unique,
                          parse_constant=int, parse_float=int)
        if not isinstance(data, dict):
            raise ValueError("expected candidate object")
        result = qualify(data, args.candidate.resolve().parent, args.revision)
    except (ValueError, OSError, RuntimeError, OverflowError) as exc:
        result = dict(status="blocked", errors={"input": str(exc)})
    print(json.dumps(result, indent=2, allow_nan=False))
    return int(result["status"] != "qualified")


if __name__ == "__main__":
    sys.exit(main())
