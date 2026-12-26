# SPDX-License-Identifier: GPL-2.0-or-later
"""Run the receiver and diagnostic dirty-object and dependency scans with editor doubles."""

from pathlib import Path
import shutil
import subprocess
import unittest


ROOT = Path(__file__).resolve().parents[3]
EDITOR = ROOT / "bridges/unity/com.blendity.livelink/Editor"
PROBE = ROOT / "tools/artist126/hub/paired/unity/PairProbe.cs"


@unittest.skipUnless(shutil.which("pwsh"), "PowerShell with Roslyn required")
class DirtyResourceTest(unittest.TestCase):
    def test_default_script_and_real_blockers(self):
        receiver = (EDITOR / "LiveLinkRecovery.cs").read_text(encoding="utf-8")
        probe = PROBE.read_text(encoding="utf-8")
        production = receiver[receiver.index("static bool IsDefaultLeaf("):receiver.index("bool Imported(")]
        replay = probe[probe.index("sealed class Blockers"):probe.index("static void Recovery(")]
        code = """
using System;
using System.IO;
using Obj = UnityEngine.Object;
using System.Linq;
using System.Text;
using UnityEditor.SceneManagement;
namespace UnityEditor.SceneManagement {
    public static class PrefabStageUtility {
        public static object GetCurrentPrefabStage() => null;
    }
}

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
public class Texture2D : Obj {}
public class OtherTexture : Texture2D {}
public class Mesh : Obj {}
public enum SerializationMode { ForceText }
public static class EditorSettings { public static SerializationMode serializationMode; }
public class Scene {
    public string path = "Cases"; public Scene scene => this;
    public bool isDirty;
    public Obj[] GetRootGameObjects() => Array.Empty<Obj>();
}
public static class SceneManager {
    public static int sceneCount = 1;
    public static Scene scene = new Scene();
    public static Scene GetActiveScene() => scene;
}
public class BlendityLink : Obj {
    public Scene gameObject => SceneManager.scene;
    public string MeshAssetGuid(int level) => "private";
}
public static class Control {
    public const string Default = "Library/unity default resources";
    const int MaxLevels = 1;
    const string Changed = "clear";
    class NativeMesh { public string Path = "Assets/private.asset", guid = "private"; }
    static class Resources {
        public static Obj[] loaded;
        public static T[] FindObjectsOfTypeAll<T>() => typeof(T) == typeof(Obj) ? (T[])(object)loaded : loaded.OfType<T>().ToArray();
    }
    static class EditorUtility {
        public static Obj[] CollectDependencies(Obj[] roots) => Array.Empty<Obj>();
        public static bool IsDirty(Obj obj) => obj.dirty;
        public static bool IsPersistent(Obj obj) => obj.persistent;
    }
    static class AssetDatabase {
        public static Obj LoadMainAssetAtPath(string path) => null;
        public static Obj[] LoadAllAssetsAtPath(string path) => Array.Empty<Obj>();
        public static string[] paths = Array.Empty<string>();
        public static string GetAssetPath(Obj obj) =>
            obj.path == "throw" ? throw new IOException() : obj.path;
        public static string[] GetAllAssetPaths() => paths ?? throw new IOException();
        public static bool IsValidFolder(string path) => false;
        public static string[] GetDependencies(string path, bool recursive) => new[] { "Assets/private.asset" };
    }
    static class RecoveryBundle { public static void CheckPath(string path) {} }
    static string Describe(Obj obj) => AssetDatabase.GetAssetPath(obj);
""" + production + replay + """
    public static void Run() {
        var row = new NativeMesh();
        void Expect(string reason, params Obj[] loaded) {
            Resources.loaded = loaded;
            if (Unused(row) != (reason == Changed) || Usage(row) != reason)
                throw new Exception("Unexpected decision for " + reason);
        }
        var builtin = new MonoScript();
        Expect(Changed, builtin, new MonoScript(), null,
            new Obj { dirty = false }, new Obj { persistent = false });
        var font = new Texture2D();
        Expect(Changed, font, builtin, new Texture2D());
        foreach (string path in new[] { null, "", "Assets/Font Texture", "Packages/x/Font Texture", "Assets/ParticleSystemForceFieldInspector.cs",
                "Packages/example/script.cs", "Assets/" + Default, "Library/other",
                Default + "/child", Default + " ", Default.ToUpperInvariant(), "Resources/unity_builtin_extra" }) {
            var suspect = new MonoScript { path = path };
            Expect("dirty persistent " + path, builtin, suspect);
            Expect("dirty persistent " + path, suspect, builtin);
            var texture = new Texture2D { path = path };
            Expect("dirty persistent " + path, font, texture);
            Expect("dirty persistent " + path, texture, font);
        }
        foreach (var suspect in new Obj[] { new Obj(), new OtherScript(), new Mesh(), new OtherTexture(),
                new Texture2D { hideFlags = HideFlags.None }, new Texture2D { hideFlags = HideFlags.Other },
                new MonoScript { hideFlags = HideFlags.None }, new MonoScript { hideFlags = HideFlags.Other } })
            Expect("dirty persistent " + Default, builtin, suspect);
        Resources.loaded = new Obj[] { builtin, new MonoScript { path = "throw" } };
        try { Unused(row); throw new Exception("unavailable metadata accepted"); }
        catch (IOException) {}
        foreach (string path in new[] { "Packages/example/shared.asset", "Assets/other.unity" }) {
            AssetDatabase.paths = new[] { path };
            Expect("asset dependency " + path, builtin);
            Expect("asset dependency " + path, font);
        }
        Resources.loaded = new Obj[] { font, new Texture2D { path = "throw" } };
        try { Unused(row); throw new Exception("unavailable texture metadata accepted"); }
        catch (IOException) {}
        AssetDatabase.paths = new[] { "Packages/x/shared.asset", "Assets/other.unity" };
        SceneManager.scene.isDirty = true;
        Resources.loaded = new Obj[] { builtin, font, new BlendityLink { dirty = false },
            new Texture2D { path = "throw" }, new Mesh { path = "Assets/local" },
            new Texture2D { path = "Packages/local" } };
        var report = Usage(row);
        foreach (string detail in new[] { "dirty scene Cases", "loaded link level=0",
                "object inspection failed IOException", "dirty persistent Assets/local",
                "dirty persistent Packages/local", "asset dependency Packages/x/shared.asset",
                "asset dependency Assets/other.unity" })
            if (!report.Contains(detail)) throw new Exception("Missing " + detail + " in " + report);
        Resources.loaded = new Obj[] { new BlendityLink { dirty = false, path = "throw" },
            new Obj { path = "Assets/artist" } };
        report = Usage(row);
        if (!report.Contains("loaded link level=0 inspection failed IOException") ||
            !report.Contains("dirty persistent Assets/artist") ||
            !report.Contains("asset dependency Packages/x/shared.asset"))
            throw new Exception("link description hid blockers");
        AssetDatabase.paths = null;
        report = Usage(row);
        if (!report.Contains("dirty scene Cases") || !report.Contains("dirty persistent Assets/artist") ||
            !report.Contains("file enumeration failed IOException"))
            throw new Exception("failed enumeration lost prior findings");
        SceneManager.scene.isDirty = false;
        Resources.loaded = new Obj[] { font, new BlendityLink { dirty = false } };
        AssetDatabase.paths = Array.Empty<string>();
        if (Unused(row)) throw new Exception("ignored loaded link");
        Resources.loaded = Enumerable.Range(0, 20).Select(i =>
            new Obj { path = "Assets/" + i + (char)10 + new string('x', 500) }).ToArray();
        AssetDatabase.paths = new[] { "Packages/last.asset" };
        report = Usage(row);
        if (!report.Contains("(+12 omitted)") || !report.Contains("asset dependency Packages/last.asset") ||
            report.Contains("Assets/8") || report.Contains((char)10) || report.Length > 2100)
            throw new Exception("report bound");
    }
}
"""
        script = "$ErrorActionPreference='Stop'\nAdd-Type -TypeDefinition @'\n" + code + "'@\n[Control]::Run()"
        result = subprocess.run(["pwsh", "-NoProfile", "-NonInteractive", "-Command", script],
                                capture_output=True, text=True, timeout=30)
        self.assertEqual(result.returncode, 0, result.stderr)
