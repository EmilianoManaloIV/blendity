# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise the disposable Unity plan reader without loading the editor."""
import json
from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory
import unittest

ROOT = Path(__file__).resolve().parents[2]
VOLUMES = ROOT / "tools/ll125/volumes"
sys.path.insert(0, str(VOLUMES))
import sandbox
import supplement


# Compile both sources together so VGPlan uses the internal strict JSON reader.
RUN = r"""
$ErrorActionPreference = 'Stop'
$probe = Get-Content -Raw tools/ll125/volumes/probes/VGProbe.cs
$reader = Get-Content -Raw bridges/unity/com.blendity.livelink/Editor/MiniJson.cs
$plan = $probe.Substring($probe.IndexOf('public sealed class VGPlan'))
Add-Type -TypeDefinition ("using System.Linq; using System.IO; using Blendity.LiveLink;`n" + $reader + "`n" + $plan)
foreach ($item in (ConvertFrom-Json -InputObject ([Console]::In.ReadToEnd()))) {
    try {
        $result = [VGPlan]::Parse($item.raw, $item.launch, $item.revision)
        ConvertTo-Json -Compress -InputObject $result
    } catch [System.IO.InvalidDataException], [System.FormatException] {
        'null'
    }
}
"""


@unittest.skipUnless(shutil.which("pwsh"), "PowerShell 7 required for in-memory C# checks")
class UnityPlan(unittest.TestCase):
    def test_sender_schedules_and_rejected_mutations(self):
        probe = (VOLUMES / "probes/VGProbe.cs").read_text(encoding="utf8")
        self.assertIn('plan=VGPlan.Parse(File.ReadAllText(FileAt("plan.json")),name,', "".join(probe.split()))
        revision = "a" * 40
        rows = []
        expected = []

        def add(launch, label, raw, result=None):
            rows.append(dict(launch=launch, revision=revision, raw=raw))
            expected.append((label, result))

        with TemporaryDirectory() as tmp:
            for case in ("controls", "wall", "legacy", "effects"):
                supplement.create_plan(Path(tmp) / case, revision, "b" * 64, sandbox.write)
            for launch in ("controls", "wall", "legacy", "effects", "offline"):
                case = "wall" if launch == "offline" else launch
                raw = (Path(tmp) / case / "plan.json").read_text(encoding="utf8")
                plan = json.loads(raw)
                add(launch, "sender", raw, {k: plan[k] for k in ("session", "reconnectedSession", "phases")})
                for key in ("session", "reconnectedSession"):
                    missing = plan.copy()
                    del missing[key]
                    add(launch, key + " missing", json.dumps(missing))
                    add(launch, key + " repeated", '{"' + key + '":null,' + raw[1:])
                    bad = [None, 0, False, "A"*32, "g"*32, "f"*31, "a"*33, "0"*31 + "\n"]
                    if key == "session" or case in ("wall", "controls"):
                        bad.append("")
                    for value in bad:
                        add(launch, (key, value), json.dumps({**plan, key: value}))
                first = plan["session"]
                add(launch, "same token", json.dumps(dict(plan, reconnectedSession=first)))
                if case in ("legacy", "effects"):
                    token = "1"*32 if first != "1"*32 else "2"*32
                    add(launch, "extra token", json.dumps(dict(plan, reconnectedSession=token)))
                phases = plan["phases"]
                for key, value in (("case", launch.upper()), ("revision", "c"*40),
                                   ("phases", phases[::-1] if len(phases) > 1 else [])):
                    add(launch, key, json.dumps({**plan, key: value}))

        run = subprocess.run(["pwsh", "-NoProfile", "-NonInteractive", "-Command", RUN],
                             cwd=ROOT, input=json.dumps(rows), capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stderr)
        results = run.stdout.splitlines()
        self.assertEqual(len(results), len(rows))
        for row, (label, result), line in zip(rows, expected, results):
            with self.subTest(launch=row["launch"], check=label):
                self.assertEqual(json.loads(line), result)


if __name__ == "__main__":
    unittest.main()
