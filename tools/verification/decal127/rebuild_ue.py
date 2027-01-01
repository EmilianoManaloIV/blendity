# SPDX-License-Identifier: GPL-2.0-or-later
"""Rebuild the disposable Lobby test and replay the supplied capture under null RHI."""
from pathlib import Path
import subprocess
import sys
import tempfile

import capture
import run_ue


def rebuild(editor, project, wire):
    root = project.parent
    if project.name != "Lobby.uproject" or not (root / "Plugins/BlendityLiveLink").is_dir():
        raise ValueError("Expected the prepared disposable Lobby project")
    scratch = Path(tempfile.mkdtemp(dir=root, prefix="build-"))
    print(scratch, flush=True)
    subprocess.run([sys.executable, "-B", Path(__file__).with_name("ue.py"), root], check=True)
    build = editor.parents[2] / "Build/BatchFiles/Build.bat"
    with (scratch / "build.log").open("wb") as log:
        subprocess.run([build, "LobbyEditor", "Win64", "Development", f"-Project={project.as_posix()}",
                        "-WaitMutex", "-MaxParallelActions=4", f"-Log={scratch / 'ubt.log'}"],
                       cwd=root, stdout=log, stderr=subprocess.STDOUT, check=True)
    capture.stage(root, wire)
    run_ue.run(editor, project)


if __name__ == "__main__":
    rebuild(*(Path(arg).resolve(strict=True) for arg in sys.argv[1:]))
