# SPDX-License-Identifier: GPL-2.0-or-later
"""Stage the probe in a fresh copy of a blank C++ project, build and cook it."""
import os
from pathlib import Path
import shutil
import subprocess
import sys


def main(engine, template):
    here = Path(__file__).resolve().parent
    artifact = Path(os.environ["VG_ARTIFACT"])
    if os.environ["VG_PHASE"] != "bake" or artifact.exists():
        raise ValueError("fresh bake only")
    project = artifact.parent / "scratch" / template.name
    shutil.copytree(template.parent, project.parent,
                    ignore=shutil.ignore_patterns("Binaries", "Intermediate", "Saved",
                                                  "DerivedDataCache", ".git"))
    plugin = Path("Plugins/BlendityLiveLink")
    shutil.copytree(here.parents[3] / "bridges/unreal" / plugin.name, project.parent / plugin)
    source = project.parent / plugin / "Source"
    shutil.copyfile(here / "LobbyProbe.h", source / "BlendityVolumes/Public/LobbyProbe.h")
    shutil.copyfile(here / "LobbyProbe.cpp", source / "BlendityVolumes/Private/LobbyProbe.cpp")
    shutil.copyfile(here / "BakeLobby.cpp", source / "BlendityLiveLink/Private/BakeLobby.cpp")
    batch = engine / "Build/BatchFiles"
    subprocess.run([batch / "Build.bat", project.stem + "Editor", "Win64", "Development",
                    "-Project=" + str(project), "-WaitMutex"], check=True)
    subprocess.run([engine / "Binaries/Win64/UnrealEditor-Cmd.exe", project,
                    "/Engine/Maps/Entry", "-unattended", "-nullrhi", "-nosplash",
                    "-ExecCmds=Blendity.BakeLobby,QUIT_EDITOR"], check=True,
                   env=dict(os.environ, VG_BAKE_PROJECT=str(project.resolve())))
    if not Path(os.environ["VG_RESULT"]).is_file():
        raise RuntimeError("editor did not finish BakeLobby")
    archive = artifact.parent / "archive"
    subprocess.run([batch / "RunUAT.bat", "BuildCookRun", "-project=" + str(project),
                    "-platform=Win64", "-clientconfig=Development", "-unattended", "-build",
                    "-cook", "-map=/Game/PackagedLobby", "-stage", "-pak", "-package",
                    "-archive", "-archivedirectory=" + str(archive)], check=True)
    staged = archive / "Windows"
    for child in staged.iterdir():
        dest = artifact if child.name == project.stem + ".exe" else artifact.parent / child.name
        if dest.exists():
            raise FileExistsError(dest)
        child.rename(dest)


if __name__ == "__main__":
    main(Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve())
