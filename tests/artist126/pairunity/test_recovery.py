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
                 "RecoveryBundle.Pack(", "a.MaintainRecovery(", "if (offered.cleanupDeferred)",
                 "a.KeepOriginal(offered)", "Row(75).superseded",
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

    @unittest.skipUnless(shutil.which("pwsh"), "PowerShell with Roslyn required")
    def test_only_explicit_keep_of_an_unchanged_deferred_original_can_pin(self):
        receiver = (Path(__file__).resolve().parents[3] /
                    "bridges/unity/com.blendity.livelink/Editor/LiveLinkRecovery.cs").read_text()
        self.assertIn("if ((row.cleanupDeferred || CanRestore(row))", receiver)
        self.assertIn("if (!CanRestore(row)) throw", receiver)
        methods = (receiver[receiver.index("void CommitRecovery("):receiver.index("void RestoreNative(")] +
                   receiver[receiver.index("void PinNative("):receiver.index("void RecoverySettings(")])
        source = """
using System;
using System.IO;
using System.Collections.Generic;
namespace UnityEngine { public class Object {} }
public class KeepControl {
    class NativeMesh {
        public string Path = "original", Bundle = "copy", package = "digest", retired = "4";
        public bool committed, cleanupDeferred, pinned, superseded;
        public long since;
    }
    static class LiveLinkClient { public static bool Drained(object a) => true; }
    static class RecoveryBundle { public static string Digest(string path) => digest; }
    static class AssetDatabase {
        public static bool DeleteAsset(string path) { deletes++; return deleteOk; }
    }
    static string digest;
    static int deletes;
    static bool deleteOk;
    int saves;
    public double nextMaintenance;
    bool imported = true, retired = true, unused, error;
    List<NativeMesh> available = new List<NativeMesh>();
    bool Retired(NativeMesh row) => retired;
    bool Imported(NativeMesh row) => imported;
    bool Vacant(NativeMesh row) => deleteOk;
    void SaveMesh(NativeMesh row) { saves++; }
    bool Unused(NativeMesh row, Action<string, UnityEngine.Object> report) {
        if (error) throw new IOException();
        if (!unused) report?.Invoke("dirty persistent", null);
        return unused;
    }
""" + methods + """
    public static void Run() {
        foreach (var mode in new[] { "keep", "edited", "journal", "package", "stale", "failed", "error", "commit" }) {
            var a = new KeepControl();
            var row = new NativeMesh();
            a.available.Add(row);
            deletes = 0;
            digest = row.package;
            deleteOk = mode == "commit";
            a.unused = deleteOk || mode == "failed";
            a.error = mode == "error";
            string refusal = null;
            try { a.CommitRecovery(row, (r, why, obj) => refusal = why); }
            catch (IOException) when (a.error) {}
            if (row.committed != deleteOk || row.pinned || deletes != (a.unused ? 1 : 0) ||
                a.saves != (deleteOk ? 1 : 0) || row.cleanupDeferred != (!a.unused && !a.error) ||
                row.cleanupDeferred != (refusal == "dirty persistent")) throw new Exception("commit " + mode);
            if (a.CanRestore(row) != deleteOk) throw new Exception("restore offered " + mode);
            if (mode == "failed") {
                // A later check after an interrupted removal may prove vacancy.
                deleteOk = true;
                if (!a.CanRestore(row)) throw new Exception("vacant recovery blocked");
                a.retired = false;
                if (a.CanRestore(row)) throw new Exception("stale vacancy");
                a.retired = true;
                deleteOk = false;
            }
            if (mode == "edited") a.imported = false;
            if (mode == "journal") a.retired = false;
            if (mode == "package") digest = "corrupt";
            if (mode == "stale") a.available.Clear();
            bool keep = mode == "keep";
            try { a.KeepOriginal(row); if (!keep) throw new Exception("accepted " + mode); }
            catch (IOException) when (!keep) {}
            if (row.pinned != keep || row.superseded != keep || deletes != (a.unused ? 1 : 0) ||
                a.saves != (deleteOk || keep ? 1 : 0) || (keep && (a.available.Count != 0 || row.retired != "")))
                throw new Exception("pin " + mode);
        }
    }
}
"""
        script = "$ErrorActionPreference='Stop'; Add-Type -TypeDefinition ([Console]::In.ReadToEnd()); [KeepControl]::Run()"
        result = subprocess.run(["pwsh", "-NoProfile", "-NonInteractive", "-Command", script],
                                input=source, capture_output=True, text=True, timeout=30)
        self.assertEqual(result.returncode, 0, result.stderr)
