# SPDX-License-Identifier: GPL-2.0-or-later
"""Check offline lighting acceptance evidence for Blendity 1.2.6."""

import argparse
from collections import Counter
import hashlib
from itertools import product
import json
import math
from pathlib import Path, PurePosixPath
import re
import sys


ROUTES = (
    "unity/built-in", "unity/urp", "unity/hdrp",
    "unity/vrchat-compatible", "unity/vrchat-missing", "unity/vrchat-mismatched",
    "unreal/static", "unreal/dynamic",
    "godot/forward-plus", "godot/mobile", "godot/compatibility",
    "blender/cycles", "blender/eevee",
)
POLICIES = ("hybrid", "blendity", "engine")
SCHEDULES = ("smart-automatic", "fully-automatic", "manual")
MODES = ("solo", "joined")
MATRIX = tuple(product(ROUTES, POLICIES, SCHEDULES, MODES))
AXES = ("route", "policy", "schedule", "mode")
DESTINATIONS = {route.split("/")[0] for route in ROUTES}
CAPABILITIES = ("native", "compatible_data", "can_rebuild", "package_missing")
STATUSES = ("Applied", "Needs Local Bake", "Needs Source Bake", "Metadata Only", "Missing Package")
NEGATIVE_PACKAGES = {"unity/vrchat-missing", "unity/vrchat-mismatched"}
PROTECTION = ("before", "partial_import", "stale_import", "mismatched_import",
              "undo", "reconnect", "reopen", "override")
SCHEDULE_TRACE = {
    "smart-automatic": (
        ("cheap-edit", "updated"), ("expensive-edit", "queued"),
        ("editing-stopped", "rebuilt"), ("full-scene", "prompted"),
        ("cancel", "retained"),
    ),
    "fully-automatic": (
        ("cheap-edit", "updated"), ("expensive-edit", "queued"),
        ("editing-stopped", "rebuilt"), ("full-scene", "rebuilt"),
    ),
    "manual": (
        ("cheap-edit", "outdated"), ("expensive-edit", "outdated"),
        ("editing-stopped", "outdated"), ("bake-changes", "rebuilt"),
    ),
}
FRAME_NAMES = ("room", "moved", "flat", "clean_room", "clean_moved")
SHA256 = re.compile(r"[0-9a-f]{64}")
GIT_SHA = re.compile(r"[0-9a-f]{40}")
PPM_SPACE = b" \t\r\n\v\f"


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def fields(value, names, label):
    require(isinstance(value, dict) and value.keys() == set(names), f"{label}: expected {', '.join(names)}")
    return value


def choice(value, choices, label):
    require(isinstance(value, str) and value in choices, f"{label}: unexpected value {value!r}")
    return value


def string(value, label):
    require(isinstance(value, str) and value.strip() and value == value.strip(), f"{label}: expected text")
    return value


def fingerprint(value, pattern, label):
    require(isinstance(value, str) and pattern.fullmatch(value), f"{label}: invalid digest")
    return value


def booleans(value, names, label):
    fields(value, names, label)
    require(all(type(item) is bool for item in value.values()), f"{label}: expected booleans")
    return value


def vector(value, size, label):
    require(isinstance(value, list) and len(value) == size, f"{label}: expected {size} components")
    require(all(type(item) in (int, float) and abs(item) <= 1e12 for item in value),
            f"{label}: expected finite numbers within +/- 1e12")
    return value


def near(actual, expected):
    return all(math.isclose(a, b, rel_tol=1e-5, abs_tol=1e-5) for a, b in zip(actual, expected))


def unique_object(pairs):
    value = dict(pairs)
    require(len(value) == len(pairs), "duplicate JSON key")
    return value


def invalid_constant(value):
    raise ValueError(f"invalid JSON number {value}")


def evidence_file(root, entry, label):
    fields(entry, ("path", "sha256"), label)
    name = string(entry["path"], label)
    digest = fingerprint(entry["sha256"], SHA256, label)
    path = PurePosixPath(name)
    require(not path.is_absolute() and not path.anchor and path.parts and
            path.parts[0] != ".." and not {"..", ""}.intersection(path.parts) and
            "\\" not in name and ":" not in name and path.as_posix() == name,
            f"{label}: use a relative path within the bundle")
    resolved = (root / path).resolve()
    require(root in resolved.parents and resolved.is_file(), f"{label}: missing bundle file {name}")
    checksum = hashlib.sha256()
    with resolved.open("rb") as stream:
        for chunk in iter(lambda: stream.read(65536), b""):
            checksum.update(chunk)
    require(resolved.stat().st_size > 0 and checksum.hexdigest() == digest,
            f"{label}: empty file or SHA-256 mismatch for {name}")
    return resolved


def capture_file(root, entry, label, capture_files):
    path = evidence_file(root, entry, label)
    require(path not in capture_files, f"{label}: capture file reused in the report")
    capture_files.add(path)
    return path


def check_log(root, entry, label, capture_files, capture_id, fallback=None):
    path = capture_file(root, entry, label, capture_files)
    with path.open(encoding="utf-8") as stream:
        require(stream.readline(1024).rstrip("\n") == f"capture_id={capture_id}",
                f"{label}: first line must identify the case")
        if fallback is not None:
            require(stream.readline(1024).rstrip("\n") == f"fallback={fallback}",
                    f"{label}: second line must identify the fallback")
        chunks = iter(lambda: stream.read(65536), "")
        require(any(any(char.isprintable() and not char.isspace() for char in chunk) for chunk in chunks),
                f"{label}: missing trace body")


def ppm_tokens(stream, path):
    # Read precisely through the fourth delimiter. A raster may start with whitespace or '#'.
    remaining = 8192
    token = bytearray()
    comment = False
    while remaining:
        remaining -= 1
        byte = stream.read(1)
        require(byte, f"{path.name}: truncated PPM header")
        if comment:
            comment = byte not in (b"\r", b"\n")
        elif byte == b"#" and not token:
            comment = True
        elif byte in PPM_SPACE:
            if token:
                yield bytes(token)
                token.clear()
        else:
            token.extend(byte)
    raise ValueError(f"{path.name}: PPM header too long")


def read_ppm(path):
    with path.open("rb") as stream:
        tokens = ppm_tokens(stream, path)
        magic, width, height, maximum = (next(tokens) for _ in range(4))
        require(magic == b"P6" and maximum == b"255" and
                re.fullmatch(rb"[0-9]{1,4}", width) and re.fullmatch(rb"[0-9]{1,4}", height),
                f"{path.name}: expected binary P6 RGB8 PPM")
        dimensions = (int(width), int(height))
        require(all(0 < axis <= 4096 for axis in dimensions), f"{path.name}: invalid PPM dimensions")
        size = math.prod(dimensions) * 3
        raster = stream.read(size + 1)
        require(len(raster) == size, f"{path.name}: wrong PPM raster length")
        return dimensions, raster


def mean_error(left, right):
    if left == right:
        return 0
    return sum(abs(a - b) for a, b in zip(left, right)) / len(left)


def check_frames(root, evidence, capture_files):
    fields(evidence, FRAME_NAMES, "frames")
    frames = {}
    settings = {}
    lighting = {}
    for name, entry in evidence.items():
        fields(entry, ("file", "camera", "exposure", "color_transform", "lighting"), f"frame {name}")
        path = capture_file(root, entry["file"], f"frame {name}", capture_files)
        frames[name] = read_ppm(path)
        settings[name] = (string(entry["camera"], "camera"),
                          vector([entry["exposure"]], 1, "exposure")[0],
                          string(entry["color_transform"], "color transform"), frames[name][0])
        lighting[name] = string(entry["lighting"], "lighting state")
    require(len(set(settings.values())) == 1, "frame settings or dimensions do not match")
    require(lighting["room"] == lighting["flat"] == lighting["clean_room"] and
            lighting["moved"] == lighting["clean_moved"] != lighting["room"],
            "frame lighting states do not match controls")
    pairs = (("room", "flat", 2, "lighting versus flat control"),
             ("room", "moved", 2, "response to moved light"),
             ("moved", "flat", 2, "moved lighting versus flat control"),
             ("room", "clean_room", 2, "initial render versus clean import"),
             ("moved", "clean_moved", 2, "moved render versus clean import"))
    errors = []
    for left, right, limit, label in pairs:
        delta = mean_error(frames[left][1], frames[right][1])
        if (delta < limit if right in ("flat", "moved") else delta > limit):
            errors.append(f"{label}: RGB8 mean absolute difference {delta:.3f}")
    return errors


def decision(policy, support):
    # The report tests local protection separately from the unprotected policy.
    if support.get("local_override"):
        return "Local Override", "none"
    if support["package_missing"]:
        return "Missing Package", "none"
    if policy != "engine" and support["compatible_data"]:
        return "Applied", "transfer"
    if policy != "blendity" and support["can_rebuild"]:
        return "Needs Local Bake", "rebuild"
    if not support["native"]:
        return "Metadata Only", "none"
    if policy == "blendity":
        return "Needs Source Bake", "source-bake"
    return "Needs Local Bake", "none"


def check_schedule(schedule, trace):
    require(isinstance(trace, list), "schedule_trace: expected event list")
    for row in trace:
        require(isinstance(row, list) and len(row) == 2, "schedule_trace: expected event and result")
        string(row[0], "schedule event")
        string(row[1], "schedule result")
    return tuple(map(tuple, trace)) == SCHEDULE_TRACE[schedule]


def check_probe(probe):
    names = ("position_before", "position_moved", "bounds_before", "bounds_moved",
             "irradiance_before", "irradiance_moved")
    fields(probe, names, "probe")
    values = {name: vector(probe[name], 6 if name.startswith("bounds") else 3, name) for name in names}
    return (near(values["position_before"], [0, 1, 0]) and
            near(values["position_moved"], [2, 1, 0]) and
            near(values["bounds_before"], [-2, 0, -2, 2, 3, 2]) and
            near(values["bounds_moved"], [0, 0, -2, 4, 3, 2]) and
            all(value >= 0 for name in ("irradiance_before", "irradiance_moved") for value in values[name]) and
            not near(values["irradiance_before"], values["irradiance_moved"]))


def check_atlas(atlas, transferred):
    fields(atlas, ("before", "repacked"), "atlas")
    names = ("owner", "mesh_revision", "uv_set", "atlas_revision", "page", "st",
             "linear_rgb", "direction", "shadowmask")
    valid = True
    for label, binding in atlas.items():
        fields(binding, names, f"atlas {label}")
        revision, page, st = (3, 0, [0.5, 0.5, 0.25, 0]) if label == "before" else (4, 1, [0.5, 0.5, 0, 0.25])
        expected = (17, 7, 1, revision, page)
        require(all(type(binding[name]) is int for name in names[:5]), "atlas binding: expected integers")
        location = vector(binding["st"], 4, "atlas scale and offset")
        rgb = vector(binding["linear_rgb"], 3, "linear RGB")
        direction = vector(binding["direction"], 3, "direction")
        shadowmask = vector(binding["shadowmask"], 4, "shadowmask")
        valid &= (tuple(binding[name] for name in names[:5]) == expected and near(location, st)
                  and all(value >= 0 for value in rgb) and max(rgb) > 1
                  and 0.999 <= math.hypot(*direction) <= 1.001 and all(0 <= c <= 1 for c in shadowmask))
        if transferred:
            valid &= (near(rgb, [8, 2, 0.5]) and near(direction, [0, 1, 0])
                      and near(shadowmask, [0.125, 0.375, 0.625, 0.875]))
    return valid


def check_protection(root, evidence, capture_files):
    fields(evidence, PROTECTION, "protected bake")
    for name, entry in evidence.items():
        capture_file(root, entry, f"protected bake {name}", capture_files)
    return len({entry["sha256"] for entry in evidence.values()}) == 1


def check_connections(row, route, mode):
    peers = row["peers"]
    require(isinstance(peers, list) and all(isinstance(peer, str) and peer in ROUTES for peer in peers),
            "peers: expected known route names")
    if mode == "solo":
        require(peers == [route] and row["slow_peer"] is None, "solo capture must contain only its receiver")
    else:
        require(len(peers) == 4 and {peer.split("/")[0] for peer in peers} == DESTINATIONS and route in peers and
                isinstance(row["slow_peer"], str) and row["slow_peer"] in peers,
                "joined capture must contain all four destinations and identify a slow peer")


def check_review(review, operator):
    fields(review, ("by", "result", "notes"), "review")
    reviewer = string(review["by"], "reviewer")
    require(reviewer.casefold() != operator.casefold(), "reviewer must be independent of the operator")
    string(review["notes"], "review notes")
    return choice(review["result"], ("approved", "rejected"), "review result") == "approved"


def check_outcome(root, row, route, policy, schedule, outcome, capture_files):
    errors = []
    support = booleans(row["capabilities"], CAPABILITIES, "capabilities")
    if route.startswith("unity/vrchat-") and support["package_missing"] != (route in NEGATIVE_PACKAGES):
        errors.append("VRChat package condition does not match route")
    status, action = decision(policy, support)
    observed = choice(row["status"], STATUSES, "status")
    actions = ("transfer", "rebuild", "source-bake", "none")
    work = choice(row["action"], actions, "action")
    policy_override = fields(row["policy_override"], ("selected", "effective", "status", "action", "reset"),
                             "per-object ownership override")
    selected = choice(policy_override["selected"], POLICIES, "selected object policy")
    effective = choice(policy_override["effective"], POLICIES, "effective object policy")
    reset = choice(policy_override["reset"], POLICIES, "reset object policy")
    override_status = choice(policy_override["status"], STATUSES, "override status")
    override_action = choice(policy_override["action"], actions, "override action")
    if selected == policy or effective != selected or reset != policy or (
            (override_status, override_action) != decision(selected, support)):
        errors.append("per-object ownership override or reset did not follow policy")
    require(type(row["native_created"]) is bool, "native_created: expected a boolean")
    if row["native_created"] != (support["native"] and not support["package_missing"]):
        errors.append("native lighting creation did not match destination capability")
    persisted = fields(row["reopened_settings"], ("policy", "schedule"), "reopened settings")
    if persisted != {"policy": policy, "schedule": schedule}:
        errors.append("policy or schedule changed after reopen")
    override = booleans(row["override"], ("effective", "writes"), "per-object local override")
    if observed != status or work != action:
        errors.append(f"expected normalized {status} and action {action}; observed {observed} and {work}")
    if not override["effective"] or override["writes"]:
        errors.append("local override was ineffective or received writes")
    if not check_schedule(schedule, row["schedule_trace"]):
        errors.append("bake schedule did not follow the selected policy")
    if not check_protection(root, row["protected_bake"], capture_files):
        errors.append("previous bake changed after a protection checkpoint")
    if outcome == "unsupported":
        fallback = fields(row["fallback"], ("kind", "notes", "log"), "fallback")
        kind = choice(fallback["kind"], ("local-bake", "native-editable", "prior-bake"), "fallback kind")
        string(fallback["notes"], "fallback notes")
        check_log(root, fallback["log"], "fallback log", capture_files, row["capture_id"], kind)
        allowed = {"local-bake": support["can_rebuild"], "native-editable": support["native"], "prior-bake": True}
        if not allowed[kind] or (support["package_missing"] and kind != "prior-bake"):
            errors.append("fallback is incompatible with observed capability or package state")
        if action in ("transfer", "rebuild"):
            errors.append("route has a supported lighting path")
        return errors
    if action not in ("transfer", "rebuild"):
        errors.append("passing route requires applied lighting or a local rebuild")
    if not check_probe(row["probe"]):
        errors.append("destination probe position, influence bounds or irradiance is wrong")
    if not check_atlas(row["atlas"], work == "transfer"):
        errors.append("destination atlas, HDR, direction or shadowmask readback is wrong")
    errors.extend(check_frames(root, row["frames"], capture_files))
    return errors


def check_row(root, row, key, operator, capture_files):
    route, policy, schedule, mode = key
    common = AXES + ("outcome", "receiver_version", "receiver_build_sha256", "packages",
                     "capture_id", "peers", "slow_peer", "log", "review")
    checks = ("capabilities", "status", "action", "native_created", "override", "policy_override",
              "reopened_settings", "schedule_trace", "protected_bake")
    outcome = choice(row.get("outcome"), ("passed", "unsupported", "failed", "blocked"), "outcome")
    extra = {
        "passed": checks + ("probe", "atlas", "frames"), "unsupported": checks + ("fallback",),
        "failed": ("reason",), "blocked": ("reason",),
    }
    fields(row, common + extra[outcome], "case")
    string(row["receiver_version"], "receiver version")
    fingerprint(row["receiver_build_sha256"], SHA256, "receiver build")
    string(row["packages"], "packages")
    check_connections(row, route, mode)
    check_log(root, row["log"], "capture log", capture_files, row["capture_id"])
    approved = check_review(row["review"], operator)
    if outcome in ("failed", "blocked"):
        return outcome, [string(row["reason"], "reason")]
    errors = check_outcome(root, row, route, policy, schedule, outcome, capture_files)
    if not approved:
        errors.append("independent reviewer rejected the capture")
    return ("failed" if errors else outcome), errors


def check_report(path):
    report = json.loads(path.read_text(encoding="utf-8"), object_pairs_hook=unique_object,
                        parse_constant=invalid_constant)
    fields(report, ("version", "kind", "revision", "build_sha256", "hardware", "fixture",
                    "operator", "cases"), "report")
    require(type(report["version"]) is int and report["version"] == 1, "unsupported report version")
    kind = choice(report["kind"], ("live", "synthetic"), "report kind")
    fingerprint(report["revision"], GIT_SHA, "candidate revision")
    fingerprint(report["build_sha256"], SHA256, "Blendity build")
    string(report["hardware"], "hardware")
    operator = string(report["operator"], "operator")
    root = path.resolve().parent
    fixture = evidence_file(root, report["fixture"], "fixture")
    require(isinstance(report["cases"], list), "cases: expected a list")
    cases = {}
    capture_ids = set()
    capture_files = {fixture}
    for row in report["cases"]:
        require(isinstance(row, dict), "case: expected an object")
        choices = (ROUTES, POLICIES, SCHEDULES, MODES)
        key = tuple(choice(row.get(axis), values, axis) for axis, values in zip(AXES, choices))
        label = " | ".join(key)
        try:
            require(key not in cases, "duplicate matrix row")
            capture_id = string(row.get("capture_id"), "capture ID")
            require(capture_id not in capture_ids, "duplicate capture ID")
            capture_ids.add(capture_id)
            cases[key] = check_row(root, row, key, operator, capture_files)
        except ValueError as error:
            raise ValueError(f"{label}: {error}") from error

    counts = Counter()
    for key in MATRIX:
        status, errors = cases.get(key, ("missing", []))
        counts[status] += 1
        if status != "passed":
            detail = " | ".join(errors)
            print(f"{status}: {' | '.join(key)}" + (f" | {detail}" if detail else ""))

    print(", ".join(f"{counts[status]} {status}" for status in ("passed", "unsupported", "failed", "blocked", "missing")))
    if kind == "synthetic":
        print("Synthetic evidence cannot establish live acceptance.")
    destinations = {key[0].split("/")[0] for key in cases if cases[key][0] == "passed"}
    if destinations != DESTINATIONS:
        print(f"Destinations without a passing lighting path: {', '.join(sorted(DESTINATIONS - destinations))}")
    return bool(kind != "live" or counts["failed"] or counts["blocked"] or counts["missing"] or
                destinations != DESTINATIONS)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument("--matrix", action="store_true", help="list the expected matrix rows")
    source.add_argument("report", type=Path, nargs="?", help="JSON capture report")
    args = parser.parse_args()
    if args.matrix:
        print("\t".join(AXES))
        for row in MATRIX:
            print("\t".join(row))
        return 0
    try:
        return int(check_report(args.report))
    except (OSError, ValueError, RuntimeError) as error:
        print(f"invalid evidence: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
