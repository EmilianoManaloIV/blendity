# SPDX-License-Identifier: GPL-2.0-or-later
"""Run the compiled disposable Unreal receiver harness against the staged replay."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile


def run(editor, project):
    scratch = Path(tempfile.mkdtemp(dir=project.parent, prefix="replay-"))
    env = os.environ.copy()
    env["UE-LocalDataCachePath"] = str(project.parent.parent / "ddc")
    args = [editor, project, "-unattended", "-nullrhi", "-NoSound", "-NoSplash", "-NoP4",
            "-NoSourceControl", "-NoLiveCoding", "-corelimit=2", "-NoAnalytics", "-NoCrashDialog",
            "-DDC=InstalledNoZenLocalFallback", "-BlendityDisposableMaps",
            "-ExecCmds=Automation RunTests Blendity.LiveLink.DecalReceiver1640; Quit",
            "-TestExit=Automation Test Queue Empty", f"-ReportExportPath={scratch / 'report'}",
            f"-abslog={scratch / 'test.log'}"]
    print(scratch, flush=True)
    with (scratch / "console.log").open("wb") as log:
        subprocess.run(args, cwd=project.parent, env=env, stdout=log, stderr=subprocess.STDOUT,
                       check=True, timeout=420)
    report = json.loads((scratch / "report/index.json").read_text(encoding="utf-8-sig"))
    cases = report["tests"]
    assert len(cases) == 1 and cases[0]["state"] == "Success" and not cases[0]["errors"]
    metadata = project.parent / "capture.json"
    if metadata.exists() and "restored" in json.loads(metadata.read_text()):
        assert b"Decal1640 restored " in (scratch / "test.log").read_bytes(), "Missing restoration check"
    print("Unreal PASS", cases[0]["warnings"], "warnings")


if __name__ == "__main__":
    run(*(Path(x).resolve(strict=True) for x in sys.argv[1:]))
