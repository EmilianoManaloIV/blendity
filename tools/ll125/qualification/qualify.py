"""Reconcile reviewed Hub observations. Never launch an editor or install a package."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import runpy
import subprocess
import sys
import tempfile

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


# Task 1126 gallery.py canonical plans. Re-pin if the shot schedule changes.
GALLERY = {
    "character": ((0, 60, 120, 180, 240, 300),
                 "7b3d547fe31a807b7355a729c14cc96853d0c9e8d7a82b6e8af83b72f8b15eda"),
    "festival": ((0, 503),
                 "1464d5edf73a51ad3d543db1d2b712b95f8a8d3171bcbc608241d3cb0ada3375"),
    "freight": ((0, 371),
                 "af9d09e8fe9662034cc1e47af440566b5eca18b1650923c2008249160c6d353a"),
    "mansion": ((0, 66),
                 "bdea7a440f3db389a80277abab5a263faaf26766ee9c6aceee5ac968624ad97c"),
    "mixed": ((0, 300),
                 "f13067a5c47a13c350a3b95338d70bf120f044b4e25dd89b5513f9c995b2fd87"),
    "night": ((0, 60, 120, 180, 240, 300),
                 "d5c81da844b2af4fc77423eb3de9b54e6e33aaa2815e822646f95e57b2ae6b0b"),
    "northlight": ((0, 123),
                 "3abcebfa740e0d388d4f516bc5c1717ac222ac1279f9b525323ac8dd09ec0794"),
    "outdoor": ((300, 360, 420),
                 "a93efb018c41ea0174593db62c4adad78c82b13bf104edeb95364593eac8ac58"),
    "underwater": ((0, 60, 120, 180, 240, 300, 360, 420, 480),
                 "37764c4ec09cf37f43191d054faa388373f0bd68cb9f6b2c20e328bccd39277e"),
    "vr": ((0, 60, 120, 180, 240, 300),
                 "543814ca99d363f9d4437c616adb0e149bb034151b8543ee1c7265b4b4ea40e5"),
}


LIVE_PLANS = {scene: plan for scene, (_, plan) in GALLERY.items()}


def load_collector():
    # collect.py imports its sibling scripts and adds tools to sys.path.
    original = sys.path[:]
    try:
        sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "visual"))
        import collect
        return collect
    finally:
        sys.path[:] = original


COLLECT = load_collector()


def replay_eye(base, scene, profile, tick, eye, revision):
    """Rebuild the manifest from the exact raw job, never writing into the bundle."""
    gallery = base / "gallery"
    folder = base / "raw" / scene / profile / str(tick) / eye
    for path in (gallery / (scene + ".json"), gallery / (scene + ".scene"), folder):
        if path.resolve() != path:
            raise ValueError("redirected visual evidence")
    for directory in (folder, folder / "native"):
        if directory.is_dir() and any(item.resolve() != item for item in directory.iterdir()):
            raise ValueError("redirected capture file")
    if COLLECT.verify.digest(gallery / (scene + ".json")) != GALLERY[scene][1]:
        raise ValueError("wrong gallery plan")
    inputs, shots = COLLECT.schedule(gallery, scene)
    observation = COLLECT.verify.read(folder / "observations.json")
    if inputs["json"] != GALLERY[scene][1] or type(observation["shot"]["tick"]) is not int:
        raise ValueError("changed plan or invalid shot clock")
    live = base / "strict" if "live" in observation else None
    options = {"wire": base / "wire"} if live and (base / "wire").exists() else {}
    with tempfile.TemporaryDirectory() as scratch:
        result = COLLECT.collect(folder, Path(scratch) / "pair", gallery, scene, profile,
                                 revision, inputs, shots[tick][eye], eye, live, **options)
    source = COLLECT.verify.digest(folder / "reference.json")
    if observation["files"]["reference.json"] != source:
        raise ValueError("changed source receipt")
    return result, source


def visual_status(cell, base, revision, receipts):
    scene, profile = cell["scene"], cell["profile"]
    frames = cell["frames"]
    ticks = GALLERY[scene][0]
    required = {"Left", "Right"} if scene == "vr" else {"Mono"}
    if (set(cell) != {"scene", "profile", "status", "frames"} or not isinstance(frames, list)
            or any(type(f["tick"]) is not int for f in frames)
            or tuple(f["tick"] for f in frames) != ticks):
        raise ValueError("incorrect gallery schedule")
    states = set()
    for frame in frames:
        tick, eyes = frame["tick"], frame["eyes"]
        if (set(frame) != {"tick", "eyes", "status"} or not isinstance(eyes, dict)
                or set(eyes) != required):
            raise ValueError("incorrect eye inventory")
        for eye, result in eyes.items():
            folder = base / "raw" / scene / profile / str(tick) / eye
            if result["status"] == "blocked":
                # Only a completely absent job may accompany a reviewed hardware exception.
                reason = result.get("reason", "")
                suffix = "/".join((scene, profile, str(tick), eye, "observations.json"))
                normalized = reason.replace(r"\\", "/")
                if (set(result) != {"status", "reason"} or folder.exists()
                        or not reason.startswith("[Errno 2]")
                        or not normalized.endswith(suffix + "'")):
                    return "failed"
                states.add("blocked")
                continue
            if (result["status"] != "review" or result["failures"] != [] or result["missing"] != []
                    or result["calibrated"] is not True or result["route"] not in ("native", "imported")
                    or not label(result["revision"]) or result["revision"] != result["run"]["revision"]
                    or type(result["run"]["frame"]) is not int
                    or type(result["run"]["time_us"]) is not int
                    or result["run"]["frame"] != tick
                    or result["run"]["time_us"] != round(tick * 1000000 / 60)):
                return "failed"
            actual, source = replay_eye(base, scene, profile, tick, eye, revision)
            if json.dumps(actual, sort_keys=True, allow_nan=False) != json.dumps(
                    result, sort_keys=True, allow_nan=False):
                return "failed"
            for digest in (source, result["manifest"]):
                if not sha(digest, 64) or digest in receipts:
                    raise ValueError("invalid or reused visual receipt")
                receipts.add(digest)
            states.add("review")
        if frame["status"] != cell["status"] or COLLECT.visual.eye_status(eyes) != frame["status"]:
            return "failed"
    if states == {"blocked"} and cell["status"] == "blocked":
        return "unavailable"
    return "pass" if states == {"review"} and cell["status"] == "review" else "failed"


def visual_rows(doc, report, receipts):
    if set(doc) != {"revision", "cells"} or not isinstance(doc["cells"], list):
        raise ValueError("expected gallery collector report")
    base = report.resolve().parent
    for cell in doc["cells"]:
        key = f'profile/{SCENE_IDS[cell["scene"]]}/{PROFILE_IDS[cell["profile"]]}'
        try:
            yield key, visual_status(cell, base, doc["revision"], receipts)
        except COLLECT.ERRORS + (RuntimeError,) as exc:
            raise ValueError(f"{key}: {exc}") from exc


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


def producer_rows(group, doc, revision, report=None, digest=None, visual_receipts=None):
    if doc["revision"] != revision:
        raise ValueError("stale producer revision")
    if group == "live":
        replay = runpy.run_path(str(Path(__file__).with_name("live_replay.py")))
        for cell in replay["verified_cells"](doc, revision, report, digest, LIVE_PLANS):
            yield f'live/{SCENE_IDS[cell["scene"]]}/{cell["app"].capitalize()}', "pass"
    elif group == "bake":
        yield from bake_rows(report, digest, revision)
    else:
        yield from visual_rows(doc, report, visual_receipts if visual_receipts is not None else set())


def reconcile(rows, root, revision, errors):
    """Only read reports already checked for path containment and SHA-256."""
    visual_receipts = set()
    for group, source in PRODUCERS.items():
        expected = {k for k in inventory() if k.startswith(group + "/")}
        try:
            if source in errors:
                raise ValueError("missing validated producer input")
            report = root / rows[source]["report"]
            digest = rows[source]["sha256"]
            raw = report.read_bytes()
            if group == "live" and hashlib.sha256(raw).hexdigest() != digest:
                raise ValueError("changed live report")
            if group == "bake" and hashlib.sha256(raw).hexdigest() != digest:
                raise ValueError("bake exception manifest digest mismatch")
            if group == "profile" and hashlib.sha256(raw).hexdigest() != digest:
                raise ValueError("changed visual report")
            doc = json.loads(raw, object_pairs_hook=unique, parse_constant=int)
            seen = set()
            receipts = visual_receipts if group == "profile" else set()
            if group == "profile":
                # Review records cannot double as capture manifests or source receipts.
                receipts.update(row["sha256"] for key, row in rows.items()
                                if key not in errors and key not in expected)
                raw_root = report.resolve().parent / "raw"
                for key in expected - errors.keys():
                    if (root / rows[key]["report"]).resolve().is_relative_to(raw_root):
                        raise ValueError("raw capture used as review evidence")
                    review = rows[key]["sha256"]
                    if review in receipts:
                        raise ValueError("reused visual review evidence")
                    receipts.add(review)
            for key, status in producer_rows(group, doc, revision, report, digest, receipts):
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
    return visual_receipts


def visual_exception(data, root, key, evidence_digests):
    """A missing job establishes absence only. Check the independent decision too."""
    if key.split("/", 2)[2] != "Unreal/Path tracing":
        return "required visual profile needs a capture"
    rows = data["rows"]
    row = rows[key]
    reviewer = rows["input/1132"]["reviewer"]
    if row["approved_by"] != reviewer or not independent(reviewer, data.get("prepared_by")):
        return "independent 1132 reviewer must approve hardware exception"
    try:
        raw = (root / row["report"]).read_bytes()
        if hashlib.sha256(raw).hexdigest() != row["sha256"]:
            return "changed hardware decision"
        record = json.loads(raw, object_pairs_hook=unique, parse_constant=int)
        expected = {k: row[k] for k in ("revision", "reason", "warning", "fallback", "approved_by")}
        expected.update(key=key, decision="hardware-unavailable")
        if (not isinstance(record, dict) or set(record) != set(expected) | {"hardware", "capability", "probe"}
                or any(record[k] != value for k, value in expected.items())
                or not label(record["hardware"]) or not label(record["capability"])):
            return "missing or inconsistent hardware decision"
        raw_root = (root / rows["input/1132"]["report"]).resolve().parent / "raw"
        probe = record["probe"]
        if (not isinstance(probe, dict) or set(probe) != {"report", "sha256"}
                or not evidence(root, probe, {})
                or (root / probe["report"]).resolve().is_relative_to(raw_root)
                or probe["sha256"] in evidence_digests):
            return "separate hardware probe required"
    except (OSError, ValueError, RecursionError):
        return "invalid hardware decision or probe"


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
        receipts = reconcile(rows, root, revision, errors)
        receipts.update(cache.values())
        for key in required["rows"]:
            if key in errors:
                continue
            if rows[key]["status"] == "unavailable":
                if key.startswith("profile/") and (problem := visual_exception(data, root, key, receipts)):
                    errors[key] = problem
                    continue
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
