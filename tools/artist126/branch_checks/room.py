# SPDX-License-Identifier: GPL-2.0-or-later
"""Run a126_branch_room against a temporary local Git repository."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile


def room(exe):
    env = {k: v for k, v in os.environ.items() if not k.upper().startswith("GIT_")}
    env.update(GIT_CONFIG_NOSYSTEM="1", GIT_CONFIG_GLOBAL=os.devnull, GIT_TERMINAL_PROMPT="0")
    with tempfile.TemporaryDirectory(dir=Path(__file__).resolve().parent) as folder:
        root = Path(folder) / "room"
        (root.parent / "room-fixture-only").touch()
        root.mkdir()

        def git(*args, data=None):
            subprocess.run(["git", *args], cwd=root, env=env, input=data, check=True)

        git("init", "-q", "--template=", "-b", "main")
        stream = []
        for i in range(1, 68):
            ref = "side" if i == 67 else "main"
            stream.append(f"commit refs/heads/{ref}\nmark :{i}\ncommitter Artist <room@example.invalid> {1700000000+i} +0000\ndata 4\nroom\n")
            if i > 1:
                stream.append(f"from :{min(65, i-1)}\n")
            stream.append(f"M 100644 inline ceiling\ndata 2\n{i:02}\n")
            if i == 1:
                stream.append("M 100644 inline floor\ndata 1\n1\n")
            if i == 66:
                stream.append("D floor\nM 100644 inline stairs\ndata 1\n2\n")
            stream.append("\n")
        git("fast-import", "--quiet", data="".join(stream).encode())
        git("restore", "--source=HEAD", "--staged", "--worktree", ".")
        git("branch", "old", "main~1")
        git("remote", "add", "origin", "https://github.com/example/room.git")
        git("update-ref", "refs/remotes/origin/main", "old")
        git("branch", "--set-upstream-to=origin/main", "main")
        subprocess.run([exe, root], check=True, env=env)


if __name__ == "__main__":
    room(Path(sys.argv[1]).resolve())
