# SPDX-License-Identifier: GPL-2.0-or-later
"""Prepare an isolated VRChat world for a manual local Build & Test."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys
import zipfile

HERE = Path(__file__).resolve().parent
UNITY = HERE.parents[3] / "bridges/unity"
sys.path.insert(0, str(UNITY))
sys.path.insert(0, str(HERE.parent))
from qualify_unity import configure
from capture import stage


def prepare(project, wire):
    companion = Path(os.environ["LOCALAPPDATA"]) / "VRChatCreatorCompanion"
    template = companion / "VRCTemplates/World"
    shutil.copytree(template, project)
    for package in ("com.vrchat.base", "com.vrchat.worlds"):
        archive = companion / "Repos" / package / (package + "-3.10.7.zip")
        with zipfile.ZipFile(archive) as sdk:
            sdk.extractall(project / "Packages" / package)
    pkg = project / "bridge/com.blendity.livelink"
    shutil.copytree(UNITY / "com.blendity.livelink", pkg)
    configure(project, pkg)
    scripts = project / "Assets/Editor"
    scripts.mkdir()
    shutil.copy2(HERE / "DecalWorld.cs", scripts)
    stage(project, wire)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("unity", type=Path)
    parser.add_argument("project", type=Path)
    parser.add_argument("wire", type=Path)
    parser.add_argument("--refresh", action="store_true", help="Retry only a previously prepared test project")
    args = parser.parse_args()
    exe = args.unity.resolve(strict=True)
    project = args.project.resolve()
    if args.refresh:
        if not (project / ".blendity-smoke-project").exists() or not (project / "capture.json").exists():
            raise ValueError("Expected a prepared test project")
        stage(project, args.wire.resolve(strict=True))
        shutil.copy2(HERE / "DecalWorld.cs", project / "Assets/Editor")
    else:
        prepare(project, args.wire.resolve(strict=True))
    log = project / "world.log"
    subprocess.run([str(exe), "-batchmode", "-quit", "-projectPath", str(project), "-logFile", str(log),
                    "-executeMethod", "DecalWorld.Create"], cwd=project, check=True, timeout=450)
    if "PASS VRChat decal scene" not in log.read_text(encoding="utf-8", errors="replace"):
        raise RuntimeError("Scene validation failed. See " + str(log))
    print("Open for local Build & Test:")
    print(subprocess.list2cmdline([str(exe), "-projectPath", str(project), "-openfile",
                                   str(project / "Assets/DecalGallery.unity")]))


if __name__ == "__main__":
    main()
