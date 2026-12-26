#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Read-only Windows payload and rollback checks for Blendity 1.2.5."""
import argparse
import configparser
import json
from pathlib import Path
import sys
import tomllib

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "tools"))
from vg124.install import rehearse as inventory

# Keep these full-build prerequisites aligned with release.yml.
FULL = """embree4.dll sycl9.dll OpenImageDenoise.dll OpenColorIO_2_5.dll Jolt.dll
avcodec-62.dll aom.dll datachannel.dll licenses/libdatachannel/LICENSE
licenses/libdatachannel/OpenSSL.txt datafiles/colormanagement/config.ocio""".split()
IDS = {"unity": "com.blendity.livelink", "godot": "Blendity Live Link",
       "unreal": "BlendityLiveLink", "blender": "blendity_livelink"}


def identity(name, path):
    text = path.read_text(encoding="utf-8-sig")
    if name == "blender":
        return tomllib.loads(text)["id"]
    if name == "godot":
        cfg = configparser.ConfigParser(interpolation=None)
        cfg.read_string(text)
        if json.loads(cfg["plugin"]["script"]) != "plugin.gd":
            raise ValueError("Unexpected Godot entry point")
        return json.loads(cfg["plugin"]["name"])
    data = json.loads(text)
    if name == "unity":
        return data["name"]
    if any(module["Name"] == path.stem and module["Type"] == "Editor"
           for module in data["Modules"]):
        return path.stem
    raise ValueError("Missing Unreal editor module")


def bridges(files, version):
    result = {}
    for name, (relative, key) in inventory.DESCRIPTORS.items():
        path = files[relative]
        info = {"id": identity(name, path), "version": inventory.bridge_version(name, path, key)}
        if info != {"id": IDS[name], "version": version}:
            raise ValueError(f"Unexpected {name} descriptor at {path}: {info}")
        result[name] = info
    return result


def differences(expected, actual):
    return {"missing": sorted(expected.keys() - actual.keys()),
            "extra": sorted(actual.keys() - expected.keys()),
            "changed": sorted(k for k in expected.keys() & actual.keys() if expected[k] != actual[k])}


def uninstaller(files):
    generated = {k for k in files if inventory.UNINSTALL_RECORD.fullmatch(k)}
    stems = {Path(k).stem.lower() for k in generated}
    if len(stems) != 1:
        raise ValueError("Expected one Inno uninstaller")
    stem = stems.pop()
    if not {stem + ".exe", stem + ".dat"} <= {k.lower() for k in generated}:
        raise ValueError("Incomplete Inno uninstaller")
    return generated


def payload(dist, app, source, kind, icons=None, baseline=None, retired=()):
    for root in (dist, app, source):
        inventory.require_directory(root)
    if app.resolve() == dist.resolve():
        raise ValueError("Need a separate installation")
    if (source / "VERSION").read_text().strip() != "1.2.5":
        raise ValueError("Expected 1.2.5 source")
    if kind == "full":
        for path in FULL:
            inventory.require_file(dist / path)
    expected = inventory.expected_files(dist, source, icons or source / "build/icons", kind)
    ids = bridges(expected, "1.2.5")
    files = inventory.files_under(app)
    generated = uninstaller(files)
    actual = inventory.hashes({k: v for k, v in files.items() if k not in generated})
    expected_hashes = inventory.hashes(expected)
    if retired and not baseline:
        raise ValueError("Retirements require an upgrade baseline")
    if baseline:
        if kind != "full":
            raise ValueError("Use an empty destination for lite")
        before = json.loads(baseline.read_text(encoding="utf-8-sig"))["files"]
        previous = before.keys() - uninstaller(before) - expected_hashes.keys()
        if set(retired) - previous:
            raise ValueError("Retire only baseline-only files")
        expected_hashes.update({k: before[k] for k in previous - set(retired)})
    diff = differences(expected_hashes, actual)
    return {"type": kind, "retired": sorted(retired), "source_bridges": ids, "installed_versions": inventory.bridge_versions(files),
            "expected_sha256": expected_hashes, "installed_sha256": actual, **diff,
            "status": "fail" if any(diff.values()) else "match"}


def snapshot(app, setup, link):
    files = inventory.files_under(app)
    uninstaller(files)
    inventory.require_file(app / "Blendity.exe")
    return {"bridges": bridges(files, "1.2.4"), "files": inventory.hashes(files),
            "retained": inventory.hashes({"setup": inventory.require_file(setup),
                                          "shortcut": inventory.require_file(link)})}


def restore(app, setup, link, baseline):
    before = json.loads(baseline.read_text(encoding="utf-8-sig"))
    after = snapshot(app, setup, link)
    return {"status": "match" if after == before else "fail",
            "files": differences(before["files"], after["files"]),
            "retained": differences(before["retained"], after["retained"]),
            "bridges": after["bridges"]}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    modes = parser.add_subparsers(dest="mode", required=True)
    candidate = modes.add_parser("payload")
    candidate.add_argument("dist", type=Path)
    candidate.add_argument("app", type=Path)
    candidate.add_argument("--type", choices=["full", "lite"], required=True)
    candidate.add_argument("--source", type=Path, default=ROOT)
    candidate.add_argument("--icons", type=Path)
    candidate.add_argument("--baseline", type=Path)
    candidate.add_argument("--retired", action="append", default=[])
    for mode in ("snapshot", "restore"):
        command = modes.add_parser(mode)
        for field in ("app", "setup", "link"):
            command.add_argument(field, type=Path)
        if mode == "restore":
            command.add_argument("baseline", type=Path)
    args = parser.parse_args()
    try:
        if args.mode == "payload":
            report = payload(args.dist, args.app, args.source, args.type, args.icons,
                             args.baseline, args.retired)
        elif args.mode == "snapshot":
            report = snapshot(args.app, args.setup, args.link)
        else:
            report = restore(args.app, args.setup, args.link, args.baseline)
    except (OSError, ValueError, KeyError, TypeError, AttributeError, configparser.Error) as error:
        print(f"Delivery check failed: {error}", file=sys.stderr)
        return 1
    print(json.dumps(report, indent=2))
    return int(report.get("status") == "fail")


if __name__ == "__main__":
    sys.exit(main())
