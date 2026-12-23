# SPDX-License-Identifier: GPL-2.0-or-later
"""Stage disposable joined projects. This command never builds or runs editors."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import sys

HERE = Path(__file__).resolve().parent
PROBES = HERE / "probes"


def prepare(repo, base):
    def git(*args):
        return subprocess.check_output(["git", "-C", repo, *args], text=True).strip()

    revision = git("rev-parse", "HEAD")
    if git("status", "--porcelain", "--", "bridges", "tools/ll125/volumes", "tools/ll125/live/readback", "VERSION"):
        raise ValueError("use a clean joined bridge and volume checkout")
    sys.path.insert(0, str(repo / "tools/ll125/volumes"))
    import sandbox as vg

    live = repo / "tools/ll125/live"
    sys.path.insert(0, str(live))
    from readback.unreal_stage import stage as stage_unreal

    base.mkdir()
    vg.project(base / "Live")
    plugin = base / "Live/Plugins/BlendityLiveLink/Source/BlendityLiveLink/Private"
    shutil.copyfile(PROBES / "JoinedObserve.cpp", plugin / "HubObserve.cpp")
    unity = base / "Unity"
    package = "com.blendity.livelink"
    modules = ("ai animation assetbundle audio imageconversion imgui jsonserialize particlesystem "
               "physics terrain terrainphysics ui uielements unitywebrequest video xr")
    vg.write(unity / "Packages/manifest.json", {"dependencies": {
        **{"com.unity.modules."+key: "1.0.0" for key in modules.split()},
        "com.unity.test-framework": "1.1.33"}})
    vg.write(unity / "ProjectSettings/ProjectVersion.txt", "m_EditorVersion: 2022.3.22f1\n")
    vg.write(unity / ".blendity-smoke-project", revision)
    (unity / "Assets/Editor").mkdir(parents=True)
    shutil.copytree(repo / "bridges/unity" / package, unity / "Packages" / package)
    shutil.copyfile(live / "readback/unity.cs", unity / "Packages" / package / "Editor/UnityReadback.cs")
    shutil.copyfile(PROBES / "JoinedProbe.cs", unity / "Packages" / package / "Editor/JoinedProbe.cs")
    for app in ("blender", "godot"):
        shutil.copytree(repo / "bridges" / app, base / "bridges" / app)
    shutil.copyfile(PROBES / "joined.gd", base / "bridges/godot/joined.gd")
    shutil.copyfile(live / "readback/godot.gd", base / "bridges/godot/godot.gd")
    for name in ("sender.cpp", "blender.py", "ue.py"):
        shutil.copyfile(PROBES / name, base / name)
    vg.write(base / "probe_revision.h", f'#define PROBE_REVISION "{revision}"\n')
    shutil.copyfile(live / "readback/blender_readback.py", base / "blender_readback.py")
    stage_unreal(base)
    vg.write(base / "sender.version", (repo / "VERSION").read_text().strip())
    if git("rev-parse", "HEAD") != revision:
        raise ValueError("revision changed while copying")
    vg.write(base / "stage.json", dict(revision=revision, files={
        path.relative_to(base).as_posix(): vg.sha(path) for path in base.rglob("*") if path.is_file()}))
    print(base, revision)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("joined", type=Path)
    parser.add_argument("base", type=Path)
    args = parser.parse_args()
    prepare(args.joined.resolve(), args.base.resolve())
