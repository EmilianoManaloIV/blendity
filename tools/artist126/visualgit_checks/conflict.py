# SPDX-License-Identifier: GPL-2.0-or-later
"""Run with the path to the linked a126_visualgit_conflict executable."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile


def exercise(executable, local_only):
    env = {k: v for k, v in os.environ.items() if not k.upper().startswith("GIT_")}
    env.update(GIT_CONFIG_NOSYSTEM="1", GIT_CONFIG_GLOBAL=os.devnull, GIT_TERMINAL_PROMPT="0")
    with tempfile.TemporaryDirectory(dir=Path(__file__).parent) as tmp:
        repo = Path(tmp).resolve() / "conflict"
        repo.mkdir()

        def git(*args, expected=0):
            run = subprocess.run(["git", "-c", "user.name=Fixture", "-c", "user.email=fixture@example.invalid",
                                  "-c", "core.hooksPath=/dev/null", *args], cwd=repo, env=env,
                                 capture_output=True, check=False)
            if run.returncode != expected:
                raise RuntimeError(run.stderr)
            return run.stdout

        def commit(side):
            (repo / "tile.png").write_bytes(side + b"\0pixels")
            git("add", "tile.png")
            git("commit", "-qm", "Fixture")

        git("init", "--template=", "-b", "main")
        commit(b"base")
        git("switch", "-c", "incoming")
        commit(b"incoming")
        git("switch", "main")
        commit(b"local")
        git("merge", "incoming", expected=1)
        if local_only:
            subprocess.run([executable, repo, "local"], check=True, env=env)
            if len(git("rev-list", "--parents", "-1", "HEAD").split()) != 3 or git("show", "HEAD:tile.png") != b"local\0pixels":
                raise RuntimeError("Expected both merge parents and local pixels")
            return
        subprocess.run([executable, repo], check=True, env=env)
        if git("ls-files", "-u") or git("show", ":tile.png") != b"incoming\0pixels":
            raise RuntimeError("Unexpected final index")


if __name__ == "__main__":
    for local_only in (False, True):
        exercise(Path(sys.argv[1]).resolve(strict=True), local_only)
