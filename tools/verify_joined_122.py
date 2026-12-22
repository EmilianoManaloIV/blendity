# SPDX-License-Identifier: GPL-2.0-or-later
"""Replay both combined workflows in isolated projects. Do not score timings here."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys


def verify(group, log):
    rows = re.findall(r"^(\d+) checks, (\d+) failed$", log, re.M)
    if len(rows) != 1 or not int(rows[0][0]) or int(rows[0][1]):
        raise ValueError("missing or failed assertions")
    prefix = {"editor": "dense edit,", "animation": "both Scene views"}[group]
    if not any(line.startswith("[ ok ] 0908: " + prefix) for line in log.splitlines()):
        raise ValueError("missing joined workflow")
    if group == "editor" and re.findall(r"^0908 cycle (\d+) completed$", log, re.M) != ["1"]:
        raise ValueError("expected one complete editor cycle")
    return int(rows[0][0])


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def run(binary, root):
    binary = binary.resolve(strict=True)
    receipt = {"binary": str(binary), "sha256": digest(binary), "checks": {}}
    root = root.resolve()
    root.mkdir(parents=True)
    for group in ("editor", "animation"):
        folder = root / group
        folder.mkdir()
        env = {k: v for k, v in os.environ.items() if not k.upper().startswith("BLENDITY_")}
        for key in ("PREFS_DIR", "CACHE_DIR", "AI_DIR", "PROJECT", "TRASH"):
            path = folder / key
            path.mkdir()
            env["BLENDITY_" + key] = str(path)
        env.update(BLENDITY_TEST_FILTER="0908:", TMP=str(folder), TEMP=str(folder), TMPDIR=str(folder))
        path = folder / "run.log"
        with path.open("xb") as stream:
            subprocess.run([str(binary), "--group", group], cwd=folder, env=env,
                           stdout=stream, stderr=subprocess.STDOUT, timeout=300, check=True)
        receipt["checks"][group] = dict(count=verify(group, path.read_text(encoding="utf-8", errors="replace")),
                                         log_sha256=digest(path))
        if digest(binary) != receipt["sha256"]:
            raise ValueError("binary changed during verification")
    (root / "checks.json").write_text(json.dumps(receipt, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(receipt["checks"]))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("root", type=Path, help="new output directory")
    args = parser.parse_args()
    try:
        run(args.binary, args.root)
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        sys.exit(str(error))
