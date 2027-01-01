# SPDX-License-Identifier: GPL-2.0-or-later
"""Run a model-free receiver test in a new scratch project. Supply a native executable and an empty directory."""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

from fixture import files
import capture

here = Path(__file__).resolve().parent
repo = here.parents[2]


def setup(name, work, environment, wire):
    root = work / name
    root.mkdir()
    for key in ("APPDATA", "LOCALAPPDATA", "BLENDITY_PREFS_DIR", "BLENDITY_TRASH", "BLENDITY_PROJECT"):
        if name == "unity" and key in ("APPDATA", "LOCALAPPDATA"):
            continue
        (root / key).mkdir()
        environment[key] = str(root / key)
    if wire:
        capture.stage(root, wire)
    else:
        for filename, data in files().items():
            (root / filename).write_bytes(data)
    return root


def blender(root, env):
    for key in ("CONFIG", "DATAFILES", "SCRIPTS", "EXTENSIONS", "RESOURCES"):
        (root / key).mkdir()
        env["BLENDER_USER_" + key] = str(root / key)
    shutil.copytree(repo / "bridges/blender/blendity_livelink", root / "blendity_livelink")
    shutil.copy2(repo / "bridges/blender/initial_sync_native.py", root)
    shutil.copy2(repo / "tests/artist126/blender/scene_fixture.py", root)
    script = "observe_blender.py" if (root / "capture.json").is_file() else "blender.py"
    shutil.copy2(here / script, root)
    shutil.copy2(here / "blender_view.py", root)
    return ["--background", "--factory-startup", "--disable-autoexec", "--python-exit-code", "1",
            "--python", str(root / script)]


def godot(root, env):
    source = repo / "bridges/godot"
    shutil.copytree(source / "addons", root / "addons")
    shutil.copy2(source / "scene126_test.gd", root)
    script = "observe_godot.gd" if (root / "capture.json").is_file() else "godot.gd"
    shutil.copy2(here / script, root)
    (root / "project.godot").write_text((source / "project.godot").read_text().split("[editor_plugins]")[0])
    return ["--headless", "--path", str(root), "--script", "res://" + script]


def unity(root, env, exe):
    source = repo / "bridges/unity"
    sys.path.insert(0, str(source))
    from qualify_unity import configure
    pkg = root / "bridge/com.blendity.livelink"
    shutil.copytree(source / "com.blendity.livelink", pkg)
    shutil.copy2(here / "DecalReplay.cs", pkg / "Tests/Editor")
    for folder in ("Assets", "Packages", "ProjectSettings"):
        (root / folder).mkdir()
    (root / "Packages/manifest.json").write_text('{"dependencies":{}}')
    (root / "ProjectSettings/ProjectVersion.txt").write_text("m_EditorVersion: " + exe.parents[1].name + "\n")
    configure(root, pkg)
    graphics = "-nographics" if env.get("BLENDITY_DECAL_HEADLESS") == "1" else "-force-d3d11"
    return ["-batchmode", graphics, "-projectPath", str(root), "-logFile", str(root / "unity.log"),
            "-runTests", "-testPlatform", "EditMode", "-testFilter", "DecalReplay1640",
            "-testResults", str(root / "result.xml")]


def run(name, exe, work, wire):
    env = {k:v for k,v in os.environ.items() if not k.upper().startswith("BLENDITY_")}
    if "--headless" in sys.argv:
        env["BLENDITY_DECAL_HEADLESS"] = "1"
    root = setup(name, work, env, wire)
    args = unity(root, env, exe) if name == "unity" else {"blender": blender, "godot": godot}[name](root, env)
    print(str(root), flush=True)
    with (root / "native.log").open("wb") as log:
        result = subprocess.run([str(exe), *args], cwd=root, env=env, stdout=log, stderr=subprocess.STDOUT, timeout=300)
    if name == "unity":
        if not (root / "result.xml").is_file():
            raise RuntimeError("Unity stopped before testing. See unity.log")
        report = ET.parse(root / "result.xml")
        assert int(report.getroot().get("passed")) == 1 and report.getroot().get("failed") == "0", root
    elif name == "godot":
        output = (root / "native.log").read_text(encoding="utf8")
        assert "SCRIPT ERROR:" not in output and "0 failures" in output, root
    else:
        assert "PASS Blender decals" in (root / "native.log").read_text(encoding="utf8"), root
    result.check_returncode()
    print(name, "PASS")


if __name__ == "__main__":
    name, exe, scratch = sys.argv[1:4]
    wire = Path(sys.argv[4]).resolve(strict=True) if len(sys.argv) > 4 and sys.argv[4] != "--headless" else None
    work = Path(tempfile.mkdtemp(prefix="native1640-", dir=Path(scratch).resolve(strict=True)))
    run(name, Path(exe).resolve(strict=True), work, wire)
