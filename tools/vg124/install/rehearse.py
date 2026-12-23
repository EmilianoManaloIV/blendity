#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare the Windows installer payload against a separate installation tree."""
import argparse
import configparser
import hashlib
import json
import re
import stat
import sys
import tomllib
from pathlib import Path


SOURCE_ROOT = Path(__file__).resolve().parents[3]
UNINSTALL_RECORD = re.compile(r"unins[0-9]{3}\.(exe|dat|msg)", re.IGNORECASE)
UNREAL_REPLAY = "bridges/unreal/BlendityLiveLink/Resources/livelink_stream.bin"
DESCRIPTORS = {
    "unity": ("bridges/unity/com.blendity.livelink/package.json", "version"),
    "unreal": ("bridges/unreal/BlendityLiveLink/BlendityLiveLink.uplugin", "VersionName"),
    "godot": ("bridges/godot/addons/blendity_livelink/plugin.cfg", "version"),
    "blender": ("bridges/blender/blendity_livelink/blender_manifest.toml", "version"),
}


def entry_mode(path):
    info = path.lstat()
    attributes = getattr(info, "st_file_attributes", 0)
    if stat.S_ISLNK(info.st_mode) or attributes & stat.FILE_ATTRIBUTE_REPARSE_POINT:
        raise ValueError(f"Unexpected filesystem link: {path}")
    return info.st_mode


def require_directory(path):
    if not stat.S_ISDIR(entry_mode(path)):
        raise ValueError(f"Expected a directory: {path}")


def require_file(path):
    if not stat.S_ISREG(entry_mode(path)):
        raise ValueError(f"Expected a regular file: {path}")
    return path


def files_under(root, *, optional=False, skip=None):
    try:
        require_directory(root)
    except FileNotFoundError:
        if optional:
            return {}
        raise

    files = {}
    pending = [root]
    while pending:
        for item in pending.pop().iterdir():
            relative = item.relative_to(root)
            if skip and skip(relative):
                continue
            mode = entry_mode(item)
            if stat.S_ISDIR(mode):
                pending.append(item)
            elif stat.S_ISREG(mode):
                files[relative.as_posix()] = item
            else:
                raise ValueError(f"Unexpected file type: {item}")
    return files


def expected_files(dist, source, icons, install_type):
    # Match packaging/windows/blendity.iss [Files], including source-license
    # and Unreal replay overlays. The release gate requires the full executable
    # for a full rehearsal even though Inno can assemble a fallback-only setup.
    files = {"Blendity.exe": require_file(dist / "Blendity.exe")}
    if install_type == "full":
        files["Blendity-full.exe"] = require_file(dist / "Blendity-full.exe")
        files.update({
            item.name: require_file(item)
            for item in dist.iterdir()
            if item.suffix.lower() == ".dll" and not stat.S_ISDIR(entry_mode(item))
        })
        for name in ("datafiles", "shaders"):
            files.update({
                f"{name}/{path}": item
                for path, item in files_under(dist / name, optional=True).items()
            })

    for root, optional in ((dist, True), (source, False)):
        files.update({
            f"licenses/{path}": item
            for path, item in files_under(root / "licenses", optional=optional).items()
        })
    files.update({
        "LICENSE": require_file(source / "LICENSE"),
        "docs/MANUAL.md": require_file(source / "docs/MANUAL.md"),
        "blendity.ico": require_file(icons / "blendity.ico"),
    })
    bridge_files = files_under(
        source / "bridges",
        skip=lambda path: path.name.lower() == "__pycache__" or path.suffix.lower() == ".pyc",
    )
    # The separate fixture is the last Inno source targeting the replay path.
    files.update({f"bridges/{path}": item for path, item in bridge_files.items()})
    files[UNREAL_REPLAY] = require_file(source / "tests/fixtures/livelink_stream.bin")
    return files


def hashes(files):
    result = {}
    for relative, path in sorted(files.items()):
        with path.open("rb") as stream:
            result[relative] = hashlib.file_digest(stream, "sha256").hexdigest()
    return result


def bridge_version(bridge, path, key):
    if bridge == "blender":
        with path.open("rb") as stream:
            version = tomllib.load(stream)[key]
    else:
        contents = path.read_text(encoding="utf-8-sig")
        if bridge == "godot":
            cfg = configparser.ConfigParser(interpolation=None)
            cfg.read_string(contents)
            version = json.loads(cfg["plugin"][key])
        else:
            version = json.loads(contents)[key]
    if not isinstance(version, str) or not version:
        raise ValueError("version must be a non-empty string")
    return version


def bridge_versions(files):
    versions = {}
    for bridge, (relative, key) in DESCRIPTORS.items():
        try:
            value = bridge_version(bridge, files[relative], key)
            versions[bridge] = {"version": value}
        except (ValueError, TypeError, KeyError, configparser.Error) as error:
            versions[bridge] = {"error": str(error)}
    return versions


def compare(dist, installed, source, icons, install_type, rollback=False):
    require_directory(dist)
    require_directory(installed)
    require_directory(source)
    require_directory(icons)
    if dist.samefile(installed):
        raise ValueError("Provide separate distribution and installation directories")
    version = require_file(source / "VERSION").read_text(encoding="utf-8").strip()
    if not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+", version):
        raise ValueError(f"Invalid release version in {source / 'VERSION'}")
    if rollback and version != "1.2.3":
        raise ValueError("--rollback requires the Blendity 1.2.3 sources")
    expected_bridge_version = "1.2.1" if rollback else version

    expected = expected_files(dist, source, icons, install_type)
    installed_files = files_under(installed)
    for relative in list(installed_files):
        if UNINSTALL_RECORD.fullmatch(relative):
            del installed_files[relative]

    expected_hashes = hashes(expected)
    installed_hashes = hashes(installed_files)
    missing = sorted(expected_hashes.keys() - installed_hashes.keys())
    extra = sorted(installed_hashes.keys() - expected_hashes.keys())
    changed = sorted(
        path for path in expected_hashes.keys() & installed_hashes.keys()
        if expected_hashes[path] != installed_hashes[path]
    )
    versions = {
        "source": bridge_versions(expected),
        "installed": bridge_versions(installed_files),
    }
    version_mismatches = [
        f"{tree}/{bridge}" for tree, bridges in versions.items()
        for bridge, detail in bridges.items() if detail.get("version") != expected_bridge_version
    ]
    return {
        "status": "fail" if missing or extra or changed or version_mismatches else "match",
        "type": install_type,
        "version": version,
        "rollback": rollback,
        "expected_bridge_version": expected_bridge_version,
        "expected_sha256": expected_hashes,
        "installed_sha256": installed_hashes,
        "missing": missing,
        "extra": extra,
        "changed": changed,
        "bridge_versions": versions,
        "version_mismatches": version_mismatches,
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("dist_root", type=Path)
    parser.add_argument("installed_root", type=Path)
    parser.add_argument("--type", choices=("full", "lite"), default="full")
    parser.add_argument("--source-root", type=Path, default=SOURCE_ROOT,
                        help="source tree used to build the installer (default: this checkout)")
    parser.add_argument("--icons-root", type=Path,
                        help="installer icon directory (default: SOURCE_ROOT/build/icons)")
    parser.add_argument("--rollback", action="store_true",
                        help="verify the historical 1.2.3 payload and its 1.2.1 bridge versions")
    args = parser.parse_args()
    icons = args.icons_root or args.source_root / "build/icons"
    try:
        report = compare(args.dist_root, args.installed_root, args.source_root, icons,
                         args.type, args.rollback)
    except (OSError, ValueError) as error:
        print(f"Cannot check installation: {error}", file=sys.stderr)
        return 1
    print(json.dumps(report, indent=2))
    return 0 if report["status"] == "match" else 1


if __name__ == "__main__":
    raise SystemExit(main())
