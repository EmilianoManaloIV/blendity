# SPDX-License-Identifier: GPL-2.0-or-later
"""Build a disposable Windows sample with the joined Godot receiver and export templates."""
import os
from pathlib import Path
import shutil
import subprocess
import sys


def main(godot):
    if os.environ["VG_PHASE"] != "bake":
        raise ValueError("expected bake phase")
    here = Path(__file__).resolve().parent
    artifact = Path(os.environ["VG_ARTIFACT"])
    if artifact.exists():
        raise FileExistsError(artifact)
    project = artifact.parent / "lobby-project"
    project.mkdir()
    for name in ("bake.gd", "player.gd", "project.godot", "export_presets.cfg"):
        shutil.copyfile(here / name, project / name)
    addon = Path("addons/blendity_livelink")
    shutil.copytree(here.parents[3] / "bridges/godot" / addon, project / addon)
    base = [godot, "--headless", "--path", str(project)]
    subprocess.run(base + ["--quit-after", "600", "--script", "res://bake.gd"], check=True)
    if not (project / "lobby.tscn").is_file() or not Path(os.environ["VG_RESULT"]).is_file():
        raise RuntimeError("missing baked scene or trace")
    subprocess.run(base + ["--export-release", "Windows Desktop", str(artifact)], check=True)


if __name__ == "__main__":
    main(sys.argv[1])
