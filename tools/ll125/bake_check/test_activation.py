# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise the Unity probe's activation and cleanup with simulated scenes."""
from pathlib import Path
import shutil
import subprocess
import unittest


POWERSHELL = shutil.which("pwsh") or shutil.which("powershell")


@unittest.skipUnless(POWERSHELL, "PowerShell Add-Type required for offline C# probe")
class ActivationTests(unittest.TestCase):
    def test_only_create_in_active_probe_and_always_restore(self):
        source = Path(__file__).with_name("BakeProbe1131.cs").read_text()
        # Substitute a marker for the Unity-only mesh and eligibility work.
        start = source.index("try", source.index("EditorSceneManager.NewScene("))
        create = source.index("var go = new GameObject(", start)
        cleanup = source.index("finally", create)
        end = source.index("var color =", cleanup)
        body = source[start:create] + "created = true; }\n" + source[cleanup:end]
        script = """
$ErrorActionPreference = 'Stop'
Add-Type -TypeDefinition @'
using System;
using EditorSceneManager = SceneManager;
public static class SceneManager {
    const int original = 1, scene = 2;
    static int active, attempts, closes;
    static bool changes, reply, created;
    static int GetActiveScene() { return active; }
    static bool SetActiveScene(int target) {
        if (target == scene) attempts++;
        if (target == original || changes) active = target;
        return reply;
    }
    static void CloseScene(int target, bool remove) {
        if (target == scene && remove && active == original) closes++;
    }
    static void Probe() {
""" + body + """
    }
    public static void Run(int initial, bool change, bool result) {
        active = initial;
        changes = change;
        reply = result;
        attempts = closes = 0;
        created = false;
        string error = null;
        try { Probe(); } catch (Exception e) { error = e.Message; }
        bool already = initial == scene;
        bool expected = already || change;
        if (created != expected || error != (expected ? null : "Cannot activate probe") ||
            attempts != (already ? 0 : 1) || closes != 1 || active != original)
            throw new Exception(String.Format("initial={0} change={1} reply={2} created={3} " +
                "error={4} attempts={5} closes={6}", initial, change, result, created, error, attempts, closes));
    }
}
'@
[SceneManager]::Run(2, $false, $false)
foreach ($change in $true, $false) {
    foreach ($reply in $true, $false) {
        [SceneManager]::Run(3, $change, $reply)
    }
}
"""
        subprocess.run([POWERSHELL, "-NoProfile", "-NonInteractive", "-Command", script], check=True)
