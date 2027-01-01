# SPDX-License-Identifier: GPL-2.0-or-later
"""Run the joined Unity replay suite in a fresh project and a disposable Sample Residence copy.

Usage: py -B qualify_unity.py UNITY_EXE KATS_HOUSE NEW_WORK_DIRECTORY
Requires the Hub native slot, joined C5/L8/A1/R8 and the matching Unity version.
"""
import argparse
import json
import os
from pathlib import Path
import shutil
import stat
import subprocess
import sys
import xml.etree.ElementTree as ET

from run_replay_tests import replay_passed
from run_sdk_tests import TIMEOUT

HERE = Path(__file__).resolve().parent
PACKAGE = "com.blendity.livelink"
REQUIRED = {
    "ManagedMeshesKeepIdentityAndOnlyUpdateExplicitFollowers",
    "SharedWallSurvivesInterruptedTransfer",
    "RoomEntryRemainsNestedAcrossReplayAndReload",
    "PairedPollReturnsOnlyNativeSceneGeometry",
    "SavedPrefabReferencesKeepPlacementAndExcludeLinkedChildren",
    "ReloadKeepsAtlasAlignedWithBothUvChannels",
    "RecordedSessionLeavesTheScene",
    "PairedPreviewKeepsNativeMeshUntilExactAndProtectsOmittedOwners",
}


def qualified(path):
    if not replay_passed(path, headless=True):
        return False
    passed = {case.get("name") for case in ET.parse(path).iter("test-case")
              if case.get("result") == "Passed"}
    return REQUIRED <= passed


def check_packages(value, packages):
    if isinstance(value, (dict, list)):
        for entry in value.values() if isinstance(value, dict) else value:
            check_packages(entry, packages)
    elif isinstance(value, str) and value.lower().startswith("file:"):
        # Embedded package lock entries use file:package-name. Reject external
        # local packages even when the owner manifest is later rewritten.
        name = value[5:]
        if name == PACKAGE:
            return
        if not name or any(c in name for c in "/\\:%") or name in (".", "..") or not (packages / name).is_dir():
            raise ValueError("External package path: " + value)


def prepare_copy(source, work):
    source, work = source.resolve(strict=True), work.resolve()
    if source == work or source in work.parents or work in source.parents:
        raise ValueError("Source and work directories must be disjoint")
    if not (source / "ProjectSettings/ProjectVersion.txt").is_file():
        raise ValueError("Expected a Unity project")
    work.mkdir(parents=True)
    project = work / "house"
    # Leave Library, user preferences, generated files and any embedded old bridge behind.
    for name in ("Assets", "Packages", "ProjectSettings"):
        ignored = shutil.ignore_patterns(PACKAGE, PACKAGE + ".meta") if name == "Packages" else None
        tree = source / name
        for path in (tree, *tree.rglob("*")):
            info = path.lstat()
            if path.is_symlink() or getattr(info, "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT:
                raise ValueError("Refusing a linked project path: " + str(path))
        shutil.copytree(tree, project / name, ignore=ignored)
    packages = project / "Packages"
    for path in packages.rglob("*.json"):
        if path.name not in ("package.json", "manifest.json", "packages-lock.json", "vpm-manifest.json"):
            continue
        check_packages(json.loads(path.read_text(encoding="utf-8-sig")), packages)
    return project


def configure(project, package):
    path = project / "Packages/manifest.json"
    manifest = json.loads(path.read_text(encoding="utf-8-sig"))
    deps = manifest["dependencies"]
    deps[PACKAGE] = "file:" + package.as_posix()
    version = (project / "ProjectSettings/ProjectVersion.txt").read_text(encoding="utf-8-sig")
    deps.setdefault("com.unity.test-framework", "1.1.33" if "2022.3." in version else "1.8.0")
    tests = manifest.setdefault("testables", [])
    if PACKAGE not in tests:
        tests.append(PACKAGE)
    path.write_text(json.dumps(manifest, indent=2), encoding="utf-8")
    (project / ".blendity-smoke-project").touch()


def stage(work):
    # Preserve ReplayTests.FixturePath's relative path from the staged L8 package.
    proof = work / "bridges/unity"
    proof.parent.mkdir()
    subprocess.run([sys.executable, "-B", HERE / "ManagedMeshCheck/prepare.py", proof], check=True)
    fixtures = work / "tests/fixtures"
    fixtures.mkdir(parents=True)
    shutil.copyfile(HERE.parents[1] / "tests/fixtures/livelink_stream.bin", fixtures / "livelink_stream.bin")
    sdk = proof / "SdkCheck"
    sdk.mkdir()
    for kind in ("Avatar", "World"):
        name = "Explicit" + kind + ".json"
        shutil.copyfile(HERE / "SdkCheck" / name, sdk / name)
    editor = proof / PACKAGE / "Tests/Editor"
    shutil.copyfile(proof / "room/engine/Room127Prefab.cs", editor / "Room127Prefab.cs")
    shutil.copyfile(HERE / "QualificationCheck/RoomPrefabTests.cs", editor / "RoomPrefabTests.cs")
    for name, guid in (("Room127Prefab", "6e510d3b6938467ab2b56b395965c627"),
                       ("RoomPrefabTests", "5614e59e3ca4464ab99a650915a071bd")):
        (editor / (name + ".cs.meta")).write_text(f"fileFormatVersion: 2\nguid: {guid}\n", encoding="utf-8")
    return proof


def run(unity, source, work):
    work = work.resolve()
    house = prepare_copy(source, work)
    proof = stage(work)
    fresh = work / "fresh"
    batch = [unity, "-batchmode", "-nographics"]
    subprocess.run(batch + ["-createProject", fresh, "-quit", "-logFile", work / "create.log"],
                   check=True, timeout=TIMEOUT)
    ok = True
    # Exercise R8 with known SDK types even when the supplied project has no SDK.
    shutil.copytree(HERE / "VrcStandIns/Avatar", fresh / "Assets/VrcStubs")
    for project in (fresh, house):
        sdk_args = ["-blendityReplaySdk", "avatar"] if project == fresh else []
        configure(project, proof / PACKAGE)
        result = work / (project.name + ".xml")
        log = work / (project.name + ".log")
        process = subprocess.run(batch + sdk_args + ["-projectPath", project, "-runTests", "-testPlatform", "EditMode",
                                 "-testFilter", "Blendity.LiveLink.Tests.ReplayTests",
                                 "-testResults", result, "-logFile", log], timeout=TIMEOUT,
                                 env=dict(os.environ, BLENDITY_MANAGED_MESH_PROOF=str(proof)))
        passed = process.returncode == 0 and qualified(result)
        print(project.name, "PASS" if passed else "FAIL", result, log)
        ok &= passed
    return int(not ok)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("unity", type=Path)
    parser.add_argument("house", type=Path)
    parser.add_argument("work", type=Path)
    args = parser.parse_args()
    sys.exit(run(args.unity, args.house, args.work))
