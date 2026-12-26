"""Reconcile reviewed Hub observations. Never launch an editor or install a package."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import runpy
import subprocess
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
            for route in ROUTES:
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


SCENE_IDS = dict(zip("northlight freight festival mansion mixed outdoor night underwater character vr".split(),
                     SCENES))
PROFILE_IDS = dict(zip(("UnityBuiltin UnityUrp UnityHdrp UnrealLumen UnrealStatic UnrealPath "
                        "GodotForwardPlus GodotMobile GodotCompatibility BlenderEevee BlenderCycles").split(),
                       (app + "/" + p for app, profiles in PROFILES.items() for p in profiles)))
BAKE_CHECK = Path(__file__).resolve().parents[1] / "bake_check/check.py"
BAKE = runpy.run_path(str(BAKE_CHECK))
ROUTES = BAKE["ROUTES"]
PRODUCERS = {"live": "input/1130", "bake": "input/1131", "profile": "input/1132"}


def visual_status(cell):
    eyes = cell["eyes"]
    if set(eyes) != ({"Left", "Right"} if cell["scene"] == "vr" else {"Mono"}):
        raise ValueError("incorrect eye inventory")
    if any(eye.get("failures") or eye["status"] == "failed" for eye in eyes.values()):
        return "failed"
    if cell["status"] == "blocked" and all(
            e["status"] == "blocked" and e.get("reason", "").startswith("[Errno 2]")
            and "pair.json" in e["reason"] for e in eyes.values()):
        return "unavailable"
    for eye in eyes.values():
        if (eye["status"] != "review" or not sha(eye["manifest"], 64)
                or eye["failures"] != [] or not label(eye["revision"])):
            return "failed"
    return "pass" if cell["status"] == "review" else "failed"


def bake_rows(report, digest, revision):
    """Only classify rows from the exact manifest validated by 1131."""
    if report is None or report.name != "manifest.json" or report.resolve() != report.absolute():
        raise ValueError("expected original bake manifest.json")
    raw = report.read_bytes()
    if hashlib.sha256(raw).hexdigest() != digest:
        raise ValueError("bake manifest digest mismatch")
    doc = json.loads(raw, object_pairs_hook=unique, parse_constant=int)
    if doc["kind"] != "capture" or doc["revision"] != revision:
        raise ValueError("expected joined bake capture")
    # Use the checker entry point so its sibling probes module resolves as in 1131.
    result = subprocess.run([sys.executable, "-B", "-E", "-s", str(BAKE_CHECK), str(report.parent)],
                            capture_output=True)
    if result.returncode:
        raise ValueError("1131 rejected bundle: " + result.stderr.decode(errors="replace").strip())
    if report.read_bytes() != raw:
        raise ValueError("bake manifest changed during validation")
    for cell in doc["rows"]:
        key = f'bake/{cell["profile"]}/{cell["route"]}'
        fields = ("receiver_version", "hardware", "project_copy", "command", "camera")
        if not all(label(cell.get(k)) for k in fields) or not sha(cell.get("fixture_sha256"), 64):
            yield key, "failed"
        elif cell["status"] == "refused":
            yield key, "unavailable" if label(cell["warning"]) else "failed"
        else:
            yield key, "pass"


def reconcile_bake_refusals(doc, rows, errors):
    for cell in doc["rows"]:
        if cell["status"] != "refused":
            continue
        key = f'bake/{cell["profile"]}/{cell["route"]}'
        if key not in errors and any(rows[key].get(k) != cell[k] for k in ("warning", "fallback")):
            errors[key] = "exception contradicts 1131 warning or fallback"


def producer_rows(group, doc, revision, report=None, digest=None):
    if group != "profile" and doc["revision"] != revision:
        raise ValueError("stale producer revision")
    if group == "live":
        for cell in doc["cells"]:
            key = f'live/{SCENE_IDS[cell["scene"]]}/{cell["app"].capitalize()}'
            yield key, "pass" if cell["status"] == "pass" and label(cell.get("evidence")) else "failed"
    elif group == "bake":
        yield from bake_rows(report, digest, revision)
    else:
        for cell in doc:
            yield f'profile/{SCENE_IDS[cell["scene"]]}/{PROFILE_IDS[cell["profile"]]}', visual_status(cell)


def reconcile(rows, root, revision, errors):
    """Only read reports already checked for path containment and SHA-256."""
    for group, source in PRODUCERS.items():
        expected = {k for k in inventory() if k.startswith(group + "/")}
        try:
            if source in errors:
                raise ValueError("missing validated producer input")
            report = root / rows[source]["report"]
            raw = report.read_bytes()
            if group == "bake" and hashlib.sha256(raw).hexdigest() != rows[source]["sha256"]:
                raise ValueError("bake exception manifest digest mismatch")
            doc = json.loads(raw, object_pairs_hook=unique, parse_constant=int)
            seen = set()
            for key, status in producer_rows(group, doc, revision, report, rows[source]["sha256"]):
                if key not in expected or key in seen:
                    raise ValueError("unexpected or duplicate producer cell " + key)
                seen.add(key)
                if key not in errors and (status == "failed" or status != rows[key]["status"]):
                    errors[key] = "contradicts " + source + " (" + status + ")"
            if seen != expected:
                raise ValueError(f"missing {len(expected - seen)} producer cells")
            if group == "bake":
                reconcile_bake_refusals(doc, rows, errors)
        except (KeyError, TypeError, ValueError, AttributeError, OSError, RecursionError) as exc:
            errors.setdefault(source, "invalid matrix: " + str(exc))
            for key in expected:
                errors.setdefault(key, "invalid " + source)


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
    rows = data.get("rows")
    if isinstance(rows, dict):
        reconcile(rows, root, revision, errors)
        for key in required["rows"]:
            if key in errors:
                continue
            if rows[key]["status"] == "unavailable":
                exceptions[key] = rows[key]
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
