"""Validate isolated Live Link bake measurements. See README.md for the fixture."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import sys
import struct

PROFILES = (
    "Unity/Built-in", "Unity/URP", "Unity/HDRP", "Unreal/Lumen",
    "Unreal/Static lighting", "Unreal/Path tracing", "Godot/Forward+",
    "Godot/Mobile", "Godot/Compatibility", "Blender/EEVEE", "Blender/Cycles",
)
ROUTES = {
    "color": ("imported", "preview"), "direction": ("imported", "preview"),
    "mask": ("imported", "preview"), "dynamic": ("live",),
    "native": ("native",), "volume": ("native", "imported"),
    "recapture": ("native",), "partial": ("imported", "native"),
    "stale": ("detached",), "cancel": ("cancelled",),
}
# Four RGB samples in scan order. Blue and red distinguish the mirror faces.
BASE = (32, 32, 32)
DIRECT = (128, 128, 128)
LIT = (160, 160, 160)
BLUE = (0, 0, 255)
RED = (255, 0, 0)
HEADER = b"P6\n2 2\n255\n"
START = ["estimate", "explicit_start", "progress"]
COMMIT = START + ["validate", "commit"]


def expected(route, status):
    """Independent targets for the controlled edit, including preserved fallback."""
    before = [LIT, DIRECT, BASE, BLUE]
    after = before.copy()
    metrics = {"static_direct": [1, 0], "moving_direct": [0, 1]}
    if status == "refused":
        return before, after, metrics
    if route in ("color", "direction", "mask", "partial", "native"):
        after[2] = RED
    if route in ("color", "direction", "mask"):
        metrics.update(uv2=[1, 2, 3, 4], linear_rgb=[2, 0, 0, 0, 1, 0])
    if route == "direction":
        metrics["incoming_rgba"] = [0.5, 0.5, 1, 1]
    if route == "mask":
        metrics["visibility_rgba"] = [0.5, 1, 1, 1]
        after[0] = (96, 96, 96)
    if route in ("dynamic", "stale"):
        metrics["static_direct"] = [0, 1]
        after[0] = DIRECT
    if route == "dynamic":
        metrics["lux_at_1m_2m"] = [100, 25]
    if status == "native":
        metrics["job"] = COMMIT
    if route == "cancel":
        metrics["job"] = START + ["cancel", "discard"]
    if route == "partial":
        metrics.update(sent_pages=[["A"], []], revisions=[14, 13])
    if route == "stale":
        metrics.update(binding_revision=13, current_revision=14, attached=False)
    if route in ("volume", "recapture"):
        metrics.update(probe_revision=14, sample_revision=14, sample_count=2 if route == "volume" else 6)
        if route == "volume":
            metrics.update(sample_kind="irradiance", seam_rgb=[64, 64, 64] * 2)
            after[2] = (64, 64, 64)
        else:
            metrics.update(sample_kind="reflection", job=COMMIT)
            after[3] = RED
    return before, after, metrics


def require(ok, message):
    if not ok:
        raise ValueError(message)


def file_at(folder, name):
    path = folder / name
    require(path.resolve() == path.absolute() and path.is_file(), f"missing or linked {name}")
    return path


def fingerprint(folder, name):
    path = file_at(folder, name)
    require(path.stat().st_size > 0, f"empty {name}")
    digest = hashlib.sha256()
    with path.open("rb") as source:
        for chunk in iter(lambda: source.read(65536), b""):
            digest.update(chunk)
    return digest.digest()


def pixels(target):
    return bytes(channel for patch in target for channel in patch)


def compare(folder, name, target):
    path = file_at(folder, name)
    require(path.stat().st_size == len(HEADER) + 12, f"bad size {name}")
    data = path.read_bytes()
    require(data.startswith(HEADER), f"invalid PPM {name}")
    for i, (actual, wanted) in enumerate(zip(data[len(HEADER):], pixels(target))):
        require(abs(actual - wanted) <= 1, f"{name} channel {i}: {actual} expected {wanted}")


def matches(actual, target):
    if isinstance(target, list):
        return (isinstance(actual, list) and len(actual) == len(target)
                and all(matches(a, b) for a, b in zip(actual, target)))
    if type(target) in (int, float):
        return type(actual) in (int, float) and actual == target
    return type(actual) is type(target) and actual == target


def check_row(folder, row):
    route, status = row["route"], row["status"]
    require(status in (*ROUTES[route], "refused"), "invalid status")
    if status == "refused":
        require(row["fallback"] == "keep" and isinstance(row["warning"], str)
                and row["warning"].strip(), "missing warning or unsafe fallback")
        log = file_at(folder, "attempt.log")
        require(log.stat().st_size <= 1048576 and row["warning"] in log.read_text("utf-8"),
                "warning missing from attempt log")
    before, after, metrics = expected(route, status)
    require(isinstance(row["observed"], dict) and row["observed"].keys() == metrics.keys(),
            "unexpected or missing measurements")
    for key, value in metrics.items():
        # JSON booleans must never count as numeric measurements.
        require(matches(row["observed"][key], value), f"unexpected {key}")
    compare(folder, "before.ppm", before)
    compare(folder, "after.ppm", after)
    compare(folder, "offline.ppm", after)
    for asset in ("native", "A", "B"):
        old, new, reopened = (fingerprint(folder, f"{phase}-{asset}.bin")
                              for phase in ("before", "after", "offline"))
        changed = asset == "A" and status in ("native", "imported", "preview")
        require((old != new) == changed, f"unexpected {asset} replacement state")
        require(reopened == new, f"lost {asset} on reopen")


def capture(folder, row):
    """Check retained full linear frames against the extracted patches."""
    for key in ("receiver_version", "hardware", "project_copy", "command", "camera"):
        require(isinstance(row[key], str) and row[key].strip(), f"missing {key}")
    require(re.fullmatch("[a-f0-9]{64}", row["fixture_sha256"]), "bad fixture digest")
    require(row["offline_restart"] is True, "offline restart required")
    header = b"P6\n1920 1080\n255\n"
    for phase in ("before", "after", "offline"):
        frame = file_at(folder, f"{phase}-frame.ppm")
        require(frame.stat().st_size == len(header) + 1920 * 1080 * 3, "bad frame size")
        with frame.open("rb") as source:
            require(source.read(len(header)) == header, "bad frame format")
            samples = bytearray()
            for y in (270, 810):
                for x in (480, 1440):
                    source.seek(len(header) + (y * 1920 + x) * 3)
                    samples.extend(source.read(3))
        require(file_at(folder, f"{phase}.ppm").read_bytes() == HEADER + samples,
                f"{phase} frame disagrees with patches")
        for asset in ("native", "A", "B"):
            with file_at(folder, f"{phase}-{asset}.bin").open("rb") as data:
                require(data.read(8) != b"control ", "synthetic asset in capture")


def unique(pairs):
    result = {}
    for key, value in pairs:
        require(key not in result, f"duplicate key {key}")
        result[key] = value
    return result


def preflight(root, profiles=PROFILES):
    from probes import collect, pairs
    reports = {}
    for profile in profiles:
        folder = root / profile
        raw = file_at(folder, "probe.log").read_bytes()
        report = collect(profile, raw)
        if not profile.startswith("Unity/"):
            for name, expected_data in pairs():
                require(file_at(folder, name).read_bytes() == expected_data, f"{profile} wrong {name}")
        if profile.startswith("Unreal/"):
            bmp = file_at(folder, "preview.bmp").read_bytes()
            header = struct.pack("<2sIIIIiiHH24x", b"BM", 62, 0, 54, 40, 1, 2, 1, 32)
            require(bmp == header + bytes.fromhex("0000d5ff00bc00ff"), "wrong Unreal HDR preview")
        reports[profile] = report
    return reports


def check_probe(row, evidence):
    route, status = row["route"], row["status"]
    require(row["probe_sha256"] == evidence["log_sha256"], "wrong probe log")
    if status == "refused":
        return
    observed = evidence["observations"]
    require(route not in ("direction", "mask"), "optional channel refused by probe")
    if route == "color" or (route == "partial" and status == "imported"):
        color = observed["color"]
        permitted = (status == "imported" and color == "legacy-import" or
                     status == "preview" and (color == "preview" or color.startswith("Tone-mapped page")))
        require(permitted, "color route contradicts probe")
    if route in ("native", "partial") and status == "native":
        native = observed["native"]
        require(native in ("eligible", "cycles-stage") or native.startswith("Eligible for CPU Lightmass preview."),
                "native preflight refused")


def validate(root):
    doc = json.loads(file_at(root, "manifest.json").read_text("utf-8"), object_pairs_hook=unique)
    require(doc["kind"] in ("capture", "control"), "unknown bundle kind")
    require(re.fullmatch("[a-f0-9]{40}", doc["revision"]), "expected full revision")
    reports = preflight(root) if doc["kind"] == "capture" else {}
    missing = {(profile, route) for profile in PROFILES for route in ROUTES}
    counts = {}
    for row in doc["rows"]:
        profile, route = row["profile"], row["route"]
        key = profile, route
        require(key in missing, f"unexpected or repeated {key}")
        missing.remove(key)
        try:
            folder = root / profile / route
            check_row(folder, row)
            if doc["kind"] == "capture":
                check_probe(row, reports[profile])
                capture(folder, row)
        except (KeyError, ValueError, OSError, TypeError) as exc:
            raise ValueError(f"{profile}/{route}: {exc}") from exc
        status = row["status"]
        counts[status] = counts.get(status, 0) + 1
    require(not missing, f"missing {sorted(missing)}")
    return doc["kind"], counts


def demo(root):
    root.mkdir()
    doc = {"kind": "control", "revision": "439a18a37aaf1b1869e652c4be4fb89f9c56d363", "rows": []}
    for profile in PROFILES:
        for route, statuses in ROUTES.items():
            status = statuses[0]
            if profile == "Blender/EEVEE" and route == "mask":
                status = "refused"
            folder = root / profile / route
            folder.mkdir(parents=True)
            before, after, observed = expected(route, status)
            row = dict(profile=profile, route=route, status=status, observed=observed)
            if status == "refused":
                row.update(warning="Synthetic unsupported mask", fallback="keep")
                (folder / "attempt.log").write_bytes(row["warning"].encode())
            for phase in ("before", "after", "offline"):
                patches = before if phase == "before" else after
                (folder / f"{phase}.ppm").write_bytes(HEADER + pixels(patches))
                for asset in ("native", "A", "B"):
                    changed = phase != "before" and asset == "A" and status in (
                        "native", "imported", "preview")
                    (folder / f"{phase}-{asset}.bin").write_bytes(
                        f"control {asset} {int(changed)}".encode())
            doc["rows"].append(row)
    (root / "manifest.json").write_text(json.dumps(doc, indent=2), encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("bundle", type=Path)
    parser.add_argument("--demo", action="store_true", help="create synthetic bundle in new directory")
    parser.add_argument("--preflight", choices=(*PROFILES, "all"), help="check isolated probe logs only")
    args = parser.parse_args()
    if args.demo and args.preflight:
        parser.error("preflight needs real receiver logs")
    try:
        root = args.bundle.resolve()
        if args.preflight:
            selected = PROFILES if args.preflight == "all" else (args.preflight,)
            print(json.dumps(preflight(root, selected), indent=2))
            return 0
        if args.demo:
            demo(root)
        kind, counts = validate(root)
        print(kind, counts, "No renderer qualification implied.")
    except (OSError, ValueError, KeyError, TypeError, RecursionError, RuntimeError) as exc:
        print(f"invalid evidence: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
