#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Rehearse full Windows payload upgrades and recovery with disposable copies."""
import argparse
import json
import os
import shutil
import stat
import sys
import tempfile
from dataclasses import dataclass
from pathlib import Path

# Use the same layout and digest primitives as the earlier installer verification.
sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from vg124.install.rehearse import DESCRIPTORS, UNREAL_REPLAY, bridge_versions, entry_mode, hashes


# Inno [Files] and release.yml's Windows full runtime gate.
REQUIRED_FILES = (
    "Blendity.exe", "Blendity-full.exe", "blendity.ico", "LICENSE", "docs/MANUAL.md",
    "embree4.dll", "sycl9.dll", "OpenImageDenoise.dll", "OpenColorIO_2_5.dll",
    "Jolt.dll", "avcodec-62.dll", "aom.dll", "datachannel.dll",
    "licenses/libdatachannel/LICENSE", "licenses/libdatachannel/OpenSSL.txt",
    "datafiles/colormanagement/config.ocio",
    *(relative for relative, _ in DESCRIPTORS.values()),
    "bridges/unity/com.blendity.livelink/Runtime/Blendity.LiveLink.asmdef",
    "bridges/unity/com.blendity.livelink/Editor/Blendity.LiveLink.Editor.asmdef",
    "bridges/unity/com.blendity.livelink/Runtime/BlendityLink.cs",
    "bridges/unity/com.blendity.livelink/Editor/LiveLinkClient.cs",
    "bridges/unreal/BlendityLiveLink/Source/BlendityLiveLink/BlendityLiveLink.Build.cs",
    "bridges/unreal/BlendityLiveLink/Source/BlendityLiveLink/Private/BlendityLiveLinkModule.cpp",
    "bridges/godot/addons/blendity_livelink/plugin.gd",
    "bridges/godot/addons/blendity_livelink/link_client.gd",
    "bridges/blender/blendity_livelink/__init__.py",
    "bridges/blender/blendity_livelink/apply.py",
    UNREAL_REPLAY,
)


@dataclass(frozen=True)
class Inventory:
    files: dict[str, str]
    directories: frozenset[str]


def checked_root(path):
    # lstat from the drive or filesystem root down so a linked ancestor is rejected.
    path = Path(os.path.abspath(path))
    for parent in [*reversed(path.parents), path]:
        if not stat.S_ISDIR(entry_mode(parent)):
            raise ValueError(f"Expected a directory: {parent}")
    return path.resolve()


def inventory(root, required=()):
    files = {}
    directories = set()
    names = set()
    pending = [root]
    while pending:
        for path in pending.pop().iterdir():
            relative = path.relative_to(root).as_posix()
            if relative.casefold() in names:
                raise ValueError(f"Windows path collision: {path}")
            names.add(relative.casefold())
            mode = entry_mode(path)
            if stat.S_ISDIR(mode):
                directories.add(relative)
                pending.append(path)
            elif stat.S_ISREG(mode) and path.lstat().st_nlink == 1:
                files[relative] = path
            else:
                raise ValueError(f"Expected an unlinked regular file or directory: {path}")

    missing = [name for name in required if name not in files or not files[name].stat().st_size]
    if missing:
        raise ValueError(f"Missing or empty full payload files in {root}: {', '.join(missing)}")
    return Inventory(hashes(files), frozenset(directories))


def verify_bridge_versions(root, expected):
    descriptors = {name: root / name for name, _ in DESCRIPTORS.values()}
    versions = bridge_versions(descriptors)
    mismatches = [
        f"{bridge} ({detail.get('version') or detail.get('error')})"
        for bridge, detail in versions.items() if detail.get("version") != expected
    ]
    if mismatches:
        raise ValueError(f"Expected bridge version {expected} in {root}: {', '.join(mismatches)}")


def verify(root, expected, phase):
    found = inventory(root)
    if found == expected:
        return
    missing = (expected.files.keys() - found.files.keys()) | (expected.directories - found.directories)
    extra = (found.files.keys() - expected.files.keys()) | (found.directories - expected.directories)
    changed = [name for name in expected.files.keys() & found.files.keys()
               if expected.files[name] != found.files[name]]
    raise ValueError(f"{phase} mismatch: missing {sorted(missing)}, extra {sorted(extra)}, "
                     f"changed {sorted(changed)}")


def make_project(root):
    # Fixture bytes for file preservation. Office Ceiling is opened in the VM runbook.
    data = {
        "Assets/Scenes/Office Ceiling.scene": b"Prior scene bytes: ceiling and lights\n",
        "Assets/Materials/Ceiling.txt": b"Prior paint bytes\n",
        "settings.txt": b"Prior project preferences\n",
    }
    for name, content in data.items():
        path = root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(content)
    return inventory(root)


def overlay(source, target, source_inventory):
    for name in sorted(source_inventory.directories):
        (target / name).mkdir(parents=True, exist_ok=True)
    for name in sorted(source_inventory.files):
        # Copy bytes so read-only flags in the input cannot block scratch overwrites.
        shutil.copyfile(source / name, target / name)


def interrupt_copy(source, target):
    with (source / "Blendity.exe").open("rb") as incoming:
        # Leave the working executable short of the candidate, even in a tiny fixture.
        length = (source / "Blendity.exe").stat().st_size
        prefix_size = min(length // 2, 64 * 1024)
        if prefix_size == (target / "Blendity.exe").stat().st_size:
            prefix_size -= 1
        prefix = incoming.read(prefix_size)
        if len(prefix) >= length:
            raise ValueError("Candidate executable changed during interrupted copy")
        with (target / "Blendity.exe").open("wb") as partial:
            partial.write(prefix)
    if (target / "Blendity.exe").read_bytes() != prefix:
        raise ValueError("Interrupted copy did not leave the expected partial file")
    return len(prefix)


def exercise(work, prior, candidate, baseline, upgrade, project, project_before, *, interrupted):
    verify(project, project_before, "Synthetic project before upgrade")
    installed = work / "installed"
    backup = work / "backup"
    backup.mkdir()
    overlay(prior, backup, baseline)
    verify(backup, baseline, "Prior backup")
    installed.mkdir()
    overlay(backup, installed, baseline)
    try:
        if interrupted:
            copied_bytes = interrupt_copy(candidate, installed)
        else:
            overlay(candidate, installed, upgrade)
            installed_expected = Inventory(baseline.files | upgrade.files,
                                           baseline.directories | upgrade.directories)
            verify(installed, installed_expected, "Completed upgrade")
            copied_bytes = None
        verify(project, project_before, "Synthetic project after upgrade")
    finally:
        # Both paths restore the exact prior inventory. Removing this private tree
        # also removes anything the completed overlay added.
        shutil.rmtree(installed)
        installed.mkdir()
        overlay(backup, installed, baseline)
        verify(installed, baseline, "Rollback")
        verify(project, project_before, "Synthetic project after rollback")
    return {
        "upgrade": "interrupted" if interrupted else "match",
        "rollback": "match",
        "project": "match",
        "partial_executable_bytes": copied_bytes,
    }


def rehearse(prior, candidate):
    prior, candidate = checked_root(prior), checked_root(candidate)
    if prior == candidate or prior in candidate.parents or candidate in prior.parents:
        raise ValueError("Provide separate, non-nested prior and candidate trees")
    baseline, upgrade = inventory(prior, REQUIRED_FILES), inventory(candidate, REQUIRED_FILES)
    if baseline == upgrade:
        raise ValueError("Prior and candidate payloads are identical")
    verify_bridge_versions(prior, "1.2.5")
    verify_bridge_versions(candidate, "1.2.6")

    # Refuse a temp location that would put rehearsal output inside an input.
    def within_input(path):
        path = path.resolve()
        return any(root == path or root in path.parents for root in (prior, candidate))

    # tempfile may create a probe file while it chooses a writable directory.
    for name in ("TMPDIR", "TEMP", "TMP"):
        setting = os.environ.get(name)
        if setting and within_input(Path(setting)):
            raise ValueError(f"{name} must be outside both input trees")
    temp_root = Path(tempfile.gettempdir()).resolve()
    if within_input(temp_root):
        raise ValueError("The temporary directory must be outside both input trees")
    with tempfile.TemporaryDirectory(prefix="blendity-installer-126-", dir=temp_root) as temporary:
        work = Path(temporary)
        project = work / "project"
        project_before = make_project(project)
        with tempfile.TemporaryDirectory(prefix="complete-", dir=work) as complete_work:
            completed = exercise(Path(complete_work), prior, candidate, baseline, upgrade,
                                 project, project_before, interrupted=False)
        with tempfile.TemporaryDirectory(prefix="interrupted-", dir=work) as interrupted_work:
            interrupted = exercise(Path(interrupted_work), prior, candidate, baseline, upgrade,
                                   project, project_before, interrupted=True)
    verify(prior, baseline, "Prior input after rehearsal")
    verify(candidate, upgrade, "Candidate input after rehearsal")
    return {
        "status": "match",
        "scope": "scratch payload files only",
        "prior_files": len(baseline.files),
        "candidate_files": len(upgrade.files),
        "completed_upgrade": completed,
        "interrupted_upgrade": interrupted,
        "input_trees": "match",
        "windows_vm": "unverified",
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("prior", type=Path, help="disposable extracted 1.2.5 full install tree")
    parser.add_argument("candidate", type=Path, help="disposable extracted 1.2.6 full install tree")
    args = parser.parse_args()
    try:
        report = rehearse(args.prior, args.candidate)
    except (OSError, ValueError) as error:
        print(f"Installer rehearsal failed: {error}", file=sys.stderr)
        return 1
    print(json.dumps(report, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
