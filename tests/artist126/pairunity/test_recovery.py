# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise the disposable probe's guard sequencing without an editor."""

from pathlib import Path
import shutil
import subprocess
import unittest


PROBE = (Path(__file__).resolve().parents[3] /
         "tools/artist126/hub/paired/unity/PairProbe.cs").read_text(encoding="utf-8")


class RecoveryTest(unittest.TestCase):
    def test_order_and_diagnostic_coverage(self):
        recovery = PROBE[PROBE.index("static void Recovery("):]
        order = ['Guard("Retired", () => a.Retired(row), () => Retirement(a, row))',
                 'Guard("Imported", () => a.Imported(row), () => Import(a, row))',
                 'Guard("Unused", () => Unused(row, ObserveUsage), () => Usage(row))',
                 "if (first)", "RecoveryBundle.Pack(", "a.MaintainRecovery()",
                 "row.committed && Vacant(row)", "a.RestoreNative(row)", "Row(75).pinned",
                 "!a.Imported(edited)", "!Unused(shared)"]
        positions = [recovery.index(token) for token in order]
        self.assertEqual(positions, sorted(positions))
        replay = PROBE[PROBE.index("static string Retirement("):PROBE.index("static void Recovery(")]
        for token in ("a.Current()", "Client.Drained(a)", "participants.Contains", "a.Unlinked",
                      "catalogRevision", "MeshKey", "meshStale", "data digest", "meta digest",
                      "ForceText", "scene.isDirty", "PrefabStageUtility", "MeshAssetGuid",
                      "CollectDependencies", "IsPersistent", "IsDirty(obj)", "GetDependencies",
                      "Packages/", "CheckPath(path)", "%YAML", "serialized GUID"):
            self.assertIn(token, replay)
        for token in ("EditorPrefs.Set", "SaveAssets", "ClearDirty", "DestroyImmediate", "Pack("):
            self.assertNotIn(token, replay)

    @unittest.skipUnless(shutil.which("pwsh"), "PowerShell with Roslyn required")
    def test_guard_cannot_resume_after_false_exception_or_changed_observation(self):
        guard = PROBE[PROBE.index("static void Guard("):PROBE.index("static string Retirement(")]
        source = """
using System;
public static class RecoveryControl {
    const string phase = "first";
""" + guard + """
    public static void Run() {
        foreach (string mode in new[] {"pass", "false", "changed", "throw", "replay throw"}) {
            int calls = 0, explanations = 0;
            bool Predicate() {
                calls++;
                if (mode == "throw") throw new Exception();
                return mode == "pass";
            }
            string Replay() {
                explanations++;
                if (mode == "replay throw") throw new Exception();
                return mode == "changed" ? Changed : "blocked";
            }
            string message = "";
            try { Guard("Unused", Predicate, Replay); }
            catch (InvalidOperationException e) { message = e.Message; }
            string expected = mode == "throw" ? "threw" : mode == "replay throw" ? "rejected, replay threw" :
                "rejected, replay=" + (mode == "changed" ? Changed : "blocked");
            if (calls != 1 || explanations != (mode == "pass" || mode == "throw" ? 0 : 1) ||
                message != (mode == "pass" ? "" : "PairRecovery owner=75 phase=first guard=Unused " + expected))
                throw new Exception(mode + " " + message);
        }
    }
}
"""
        script = "$ErrorActionPreference='Stop'\nAdd-Type -TypeDefinition @'\n" + source + "'@\n[RecoveryControl]::Run()"
        result = subprocess.run(["pwsh", "-NoProfile", "-NonInteractive", "-Command", script],
                                capture_output=True, text=True, timeout=30)
        self.assertEqual(result.returncode, 0, result.stderr)
