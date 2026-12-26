# SPDX-License-Identifier: GPL-2.0-or-later
"""Run the receiver and diagnostic dirty-object and dependency scans with editor doubles."""

from pathlib import Path
import shutil
import subprocess
import unittest


ROOT = Path(__file__).resolve().parents[3]
EDITOR = ROOT / "bridges/unity/com.blendity.livelink/Editor"
PROBE = ROOT / "tools/artist126/hub/paired/unity/PairProbe.cs"


def scan(source, method, following):
    start = source.index("foreach (var obj in Resources.FindObjectsOfTypeAll", source.index(method))
    return source[start:source.index(following, start)]


@unittest.skipUnless(shutil.which("pwsh"), "PowerShell with Roslyn required")
class DirtyResourceTest(unittest.TestCase):
    def test_default_script_and_real_blockers(self):
        receiver = (EDITOR / "LiveLinkRecovery.cs").read_text(encoding="utf-8")
        probe = PROBE.read_text(encoding="utf-8")
        helper = receiver[receiver.index("static bool IsDefaultEditorScript("):receiver.index("static bool Unused(")]
        production = scan(receiver, "static bool Unused(", "bool Imported(")
        replay = scan(probe, "static string Usage(", "static void Recovery(")
        code = """
using System;
using System.IO;
using Obj = UnityEngine.Object;
namespace UnityEngine {
    public class Object {
        public bool dirty = true, persistent = true;
        public string path = Control.Default;
        public HideFlags hideFlags = HideFlags.HideAndDontSave;
        public static implicit operator bool(Object obj) => obj != null;
    }
}
public enum HideFlags { None, HideAndDontSave, Other }
public class MonoScript : Obj {}
public class OtherScript : MonoScript {}
public static class Control {
    public const string Default = "Library/unity default resources";
    const string Changed = "clear";
    class NativeMesh { public string Path = "Assets/private.asset", guid = "private"; }
    static class Resources {
        public static Obj[] loaded;
        public static T[] FindObjectsOfTypeAll<T>() => (T[])(object)loaded;
    }
    static class EditorUtility {
        public static bool IsDirty(Obj obj) => obj.dirty;
        public static bool IsPersistent(Obj obj) => obj.persistent;
    }
    static class AssetDatabase {
        public static string[] paths = Array.Empty<string>();
        public static string GetAssetPath(Obj obj) =>
            obj.path == "throw" ? throw new IOException() : obj.path;
        public static string[] GetAllAssetPaths() => paths;
        public static bool IsValidFolder(string path) => false;
        public static string[] GetDependencies(string path, bool recursive) => new[] { "Assets/private.asset" };
    }
    static class RecoveryBundle { public static void CheckPath(string path) => throw new Exception(path); }
    static string Describe(Obj obj) => obj.path;
""" + helper + "static bool Production(NativeMesh row) {" + production + """
    static string Replay(NativeMesh row) {
""" + replay + """
    public static void Run() {
        var row = new NativeMesh();
        void Expect(string reason, params Obj[] loaded) {
            Resources.loaded = loaded;
            if (Production(row) != (reason == Changed) || Replay(row) != reason)
                throw new Exception("Unexpected decision for " + reason);
        }
        var builtin = new MonoScript();
        Expect(Changed, builtin, new MonoScript(), null,
            new Obj { dirty = false }, new Obj { persistent = false });
        foreach (string path in new[] { null, "", "Assets/ParticleSystemForceFieldInspector.cs",
                "Packages/example/script.cs", "Assets/" + Default, "Library/other",
                Default + "/child", Default + " ", Default.ToUpperInvariant(), "Resources/unity_builtin_extra" }) {
            var suspect = new MonoScript { path = path };
            Expect("dirty persistent " + path, builtin, suspect);
            Expect("dirty persistent " + path, suspect, builtin);
        }
        foreach (var suspect in new Obj[] { new Obj(), new OtherScript(),
                new MonoScript { hideFlags = HideFlags.None }, new MonoScript { hideFlags = HideFlags.Other } })
            Expect("dirty persistent " + Default, builtin, suspect);
        Resources.loaded = new Obj[] { builtin, new MonoScript { path = "throw" } };
        try { Production(row); throw new Exception("unavailable metadata accepted"); }
        catch (IOException) {}
        foreach (string path in new[] { "Packages/example/shared.asset", "Assets/other.unity" }) {
            AssetDatabase.paths = new[] { path };
            Expect("asset dependency " + path, builtin);
        }
    }
}
"""
        script = "$ErrorActionPreference='Stop'\nAdd-Type -TypeDefinition @'\n" + code + "'@\n[Control]::Run()"
        result = subprocess.run(["pwsh", "-NoProfile", "-NonInteractive", "-Command", script],
                                capture_output=True, text=True, timeout=30)
        self.assertEqual(result.returncode, 0, result.stderr)
