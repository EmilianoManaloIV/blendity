# SPDX-License-Identifier: GPL-2.0-or-later
"""Run the joined artist workflow group in a fresh offline scratch project."""

import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile


CASES = (
    "Artist offline recovery commits only the collider and reopens local lighting",
    "Artist import refuses a changed loose scene without replacing existing work",
    "Artist opening a folder with a missing editor stays in Installations",
)


def verify(output):
    lines = output.rstrip().splitlines()
    if any("[FAIL]" in line or line.lstrip().startswith("FAIL ") for line in lines):
        raise ValueError("Artist workflow reported a failure")
    summaries = [line for line in lines if re.search(r"[0-9]+ checks, [0-9]+ failed", line)]
    if len(summaries) != 1 or summaries[0] != lines[-1] or not re.fullmatch(
            r"[1-9][0-9]* checks, 0 failed", summaries[0]):
        raise ValueError("Expected one successful final unit-test summary")
    passed = re.findall(r"^\[ ok \] (.+) \([0-9]+ ms\)$", "\n".join(lines), re.MULTILINE)
    if sorted(passed) != sorted(CASES):
        raise ValueError(f"Expected each artist workflow case once, saw {passed!r}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tests", type=Path, help="Joined blendity_tests executable")
    args = parser.parse_args()
    exe = args.tests.resolve()
    if not exe.is_file():
        parser.error(f"Missing test executable {exe}")
    with tempfile.TemporaryDirectory(prefix="artist-flow-127-") as folder:
        env = {k: v for k, v in os.environ.items()
               if not k.upper().startswith(("BLENDITY_", "GIT_"))}
        for key in ("TEST_DIR", "PROJECT", "TRASH", "PREFS_DIR", "CACHE_DIR"):
            env["BLENDITY_" + key] = str(Path(folder) / key.lower())
        env.update(GIT_ALLOW_PROTOCOL="", GIT_TERMINAL_PROMPT="0",
                   GIT_CONFIG_NOSYSTEM="1", GIT_CONFIG_GLOBAL=os.devnull)
        result = subprocess.run([str(exe), "--group", "p127_artist_flow127"], cwd=folder,
                                env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                text=True, encoding="utf-8", errors="replace")
        print(result.stdout, end="")
        if result.returncode:
            raise SystemExit(f"Artist workflow exited with {result.returncode}")
        try:
            verify(result.stdout)
        except ValueError as exc:
            raise SystemExit(str(exc)) from exc


if __name__ == "__main__":
    main()
