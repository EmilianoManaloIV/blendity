// SPDX-License-Identifier: GPL-2.0-or-later
// Injected only into a fresh copy of the measured package.
using System;
using System.Collections.Generic;
using System.IO;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.Rendering;

namespace Blendity.LiveLink
{
    // Keep native EditorPrefs cost and semantics for the journal. Only keys
    // created in this run can be deleted. The pairing itself stays in memory.
    internal static class TrialPrefs
    {
        static readonly HashSet<string> written = new HashSet<string>();
        static readonly string prefix = "Blendity.Measure." + Environment.GetEnvironmentVariable("BLENDITY_UNITY_RUN") + ".";
        static string scene, pair;

        internal static void Bind(string key, string value)
        {
            if (string.IsNullOrEmpty(key) || string.IsNullOrEmpty(value) || scene != null || HasKey(key))
                throw new IOException("Reused Unity pairing.");
            scene = key;
            pair = value;
        }

        static string Scoped(string key)
        {
            string name = prefix + key;
            if (!written.Contains(name) && EditorPrefs.HasKey(name))
                throw new IOException("Unity trial preference already present.");
            return name;
        }

        static string Write(string key)
        {
            if (key == scene) throw new IOException("Refusing to persist pairing.");
            string name = Scoped(key);
            written.Add(name);
            return name;
        }

        internal static string GetString(string key, string fallback = "") =>
            key == scene ? pair : EditorPrefs.GetString(Scoped(key), fallback);
        internal static int GetInt(string key, int fallback = 0) => EditorPrefs.GetInt(Scoped(key), fallback);
        internal static bool GetBool(string key, bool fallback = false) => EditorPrefs.GetBool(Scoped(key), fallback);
        internal static bool HasKey(string key) => key == scene || EditorPrefs.HasKey(Scoped(key));
        internal static void SetInt(string key, int value) => EditorPrefs.SetInt(Write(key), value);
        internal static void SetBool(string key, bool value) => EditorPrefs.SetBool(Write(key), value);
        internal static void SetString(string key, string value) => EditorPrefs.SetString(Write(key), value);
        internal static void DeleteKey(string key)
        {
            string name = Scoped(key);
            if (written.Contains(name)) EditorPrefs.DeleteKey(name);
        }

        internal static void Clear()
        {
            scene = pair = null;
            bool clean = true;
            foreach (string name in written)
            {
                EditorPrefs.DeleteKey(name);
                clean &= !EditorPrefs.HasKey(name);
            }
            if (!clean) throw new IOException("Unity journal cleanup failed.");
            written.Clear();
        }
    }

    public sealed partial class LiveLinkApplier
    {
        internal bool MeasurementBound(string pair) =>
            Bound && scope != null && scope.Ready && scope.Pair == pair;

        internal bool MeasurementIdle() => seen == null && participants.Count == 10 &&
            meshStale.Count == 0 && colliderStale.Count == 0 && LiveLinkClient.Drained(this);

        internal bool RecoveryFiles(List<string> paths, List<long> sizes)
        {
            foreach (var entry in NativeInventory())
            {
                string path = Path.GetFullPath(entry.Bundle);
                bool present = File.Exists(path);
                if (present != !string.IsNullOrEmpty(entry.package) ||
                    (present && RecoveryBundle.Digest(path) != entry.package)) return false;
                paths.Add(path);
                sizes.Add(present ? new FileInfo(path).Length : -1L);
            }
            return paths.Count > 0;
        }

        internal ulong MeasurementRevision()
        {
            string lane = TrialPrefs.GetString(journal + "10.mesh", "");
            return lane.EndsWith("/final/mesh", StringComparison.Ordinal)
                ? SyncScope.Number(lane.Split('/')[0]) : 0;
        }
    }

    public static class MeasureRoom
    {
        [Serializable] sealed class Record
        {
            public string run = Run, session = Session;
            public int pid = System.Diagnostics.Process.GetCurrentProcess().Id;
            public string version = Application.unityVersion, device = SystemInfo.graphicsDeviceType.ToString();
            public bool builtin = GraphicsSettings.currentRenderPipeline == null;
            public string package, token, windowsProfile, USERPROFILE, APPDATA, LOCALAPPDATA;
            public bool clean;
            public List<string> bundlePaths = new List<string>();
            public List<long> bundleSizes = new List<long>();
            public int stage, frame;
            public ulong revision;
            public float visible_x;
            public bool rendered, settled, synthetic = false;
            public List<string> meshes = new List<string>(), materials = new List<string>(), textures = new List<string>();
        }

        static readonly string Run = Environment.GetEnvironmentVariable("BLENDITY_UNITY_RUN");
        static readonly string Root = Environment.GetEnvironmentVariable("BLENDITY_UNITY_IO");
        static string Pair;
        static string Session, profile;
        static LiveLinkApplier receiver;
        static SceneView view;
        static int stage, frame, messages;
        static double lastChange;
        static ulong previous;
        static Record pending;
        static readonly int[] Owners = {10,11,12,13,14,15,20,21,22,23};

        static string FileName(string name) => Path.Combine(Root, name);

        static void Publish(string name, Record row)
        {
            File.WriteAllText(FileName(name + ".tmp"), JsonUtility.ToJson(row));
            File.Move(FileName(name + ".tmp"), FileName(name + ".json"));
        }

        [System.Runtime.InteropServices.DllImport("shell32.dll", CharSet = System.Runtime.InteropServices.CharSet.Unicode)]
        static extern int SHGetFolderPath(IntPtr hwnd, int id, IntPtr token, int flags, System.Text.StringBuilder path);

        static void ValidateProfile()
        {
            var path = new System.Text.StringBuilder(260);
            if (SHGetFolderPath(IntPtr.Zero, 0x28, IntPtr.Zero, 0, path) != 0)
                throw new IOException("Cannot establish Windows profile.");
            profile = path.ToString();
            string expected = Path.GetFullPath(Path.Combine(Root, "..", "unity-profile"));
            void Check(string variable, string target)
            {
                string value = Environment.GetEnvironmentVariable(variable);
                if (!Directory.Exists(value) || !string.Equals(Path.GetFullPath(value), target,
                        StringComparison.OrdinalIgnoreCase)) throw new IOException("Unexpected " + variable);
            }
            Check("BLENDITY_MEASURE_WINDOWS_PROFILE", profile);
            Check("USERPROFILE", expected);
            Check("APPDATA", Path.Combine(expected, "AppData", "Roaming"));
            Check("LOCALAPPDATA", Path.Combine(expected, "AppData", "Local"));
            Check("BLENDITY_UNITY_RECOVERY", Path.GetFullPath(Path.Combine(Root, "..", "recovery")));
        }

        static void Cleanup()
        {
            Pair = null;
            TrialPrefs.Clear();
        }

        public static void Start()
        {
            string expected = Path.GetFullPath(Path.Combine(Root, "..", "unity-project", "Assets"));
            if (string.IsNullOrEmpty(Run) || !Directory.Exists(Root) || Application.isBatchMode ||
                !string.Equals(expected, Path.GetFullPath(Application.dataPath), StringComparison.OrdinalIgnoreCase) ||
                GraphicsSettings.currentRenderPipeline || SystemInfo.graphicsDeviceType != GraphicsDeviceType.Direct3D11 ||
                LiveLinkClient.Busy) throw new InvalidOperationException("Expected a fresh windowed Unity receiver.");
            EditorApplication.update += Tick;
            EditorApplication.quitting += Cleanup;
            AssemblyReloadEvents.beforeAssemblyReload += Cleanup;
            ValidateProfile();
            Pair = Environment.GetEnvironmentVariable("BLENDITY_MEASURE_PAIR");
            Environment.SetEnvironmentVariable("BLENDITY_MEASURE_PAIR", null);
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            if (!EditorSceneManager.SaveScene(scene, "Assets/Measurement.unity")) throw new IOException("Save failed.");
            TrialPrefs.Bind(LiveLinkApplier.SceneKey(), Pair);
            view = EditorWindow.GetWindow<SceneView>();
            view.in2DMode = false;
            view.orthographic = true;
            view.pivot = new Vector3(-1.5f, 1.5f, 3.1f);
            view.rotation = Quaternion.Euler(0, 180, 0);
            view.size = 2.5f;
            Camera.onPreCull += Before;
            Camera.onPostRender += After;
            if (!LiveLinkClient.Connect(int.Parse(Environment.GetEnvironmentVariable("BLENDITY_UNITY_PORT"))))
                throw new IOException("Unity receiver refused connection.");
        }

        static void Tick()
        {
            if (File.Exists(FileName("close")))
            {
                EditorApplication.update -= Tick;
                LiveLinkClient.Held = true;
                int status = 1;
                try
                {
                    try { LiveLinkClient.Disconnect(); }
                    finally { Cleanup(); }
                    EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
                    Publish("closed", new Record { clean = true });
                    status = 0;
                }
                finally { EditorApplication.Exit(status); }
                return;
            }
            var live = LiveLinkClient.Applier;
            if (!LiveLinkClient.Connected || live == null || !live.MeasurementBound(Pair)) return;
            if (!LiveLinkClient.Held) LiveLinkClient.Held = true;
            if (receiver == null)
            {
                receiver = live;
                Session = Hash128.Compute(live.Session).ToString();
                var info = UnityEditor.PackageManager.PackageInfo.FindForAssembly(typeof(LiveLinkClient).Assembly);
                Publish("paired", new Record {
                    package = info.resolvedPath, windowsProfile = profile,
                    USERPROFILE = Environment.GetEnvironmentVariable("USERPROFILE"),
                    APPDATA = Environment.GetEnvironmentVariable("APPDATA"),
                    LOCALAPPDATA = Environment.GetEnvironmentVariable("LOCALAPPDATA")
                });
            }
            if (messages != LiveLinkClient.Messages || !live.MeasurementIdle())
            {
                messages = LiveLinkClient.Messages;
                lastChange = EditorApplication.timeSinceStartup;
            }
            if (stage <= 11 && File.Exists(FileName("arm-" + stage))) view.Repaint();
        }

        static string Identity(UnityEngine.Object item)
        {
#if UNITY_6000_5_OR_NEWER
            return EntityId.ToULong(item.GetEntityId()).ToString();
#else
            return item.GetInstanceID().ToString();
#endif
        }

        static bool Active(Camera camera) => view && camera == view.camera && camera.orthographic &&
            LiveLinkClient.Connected && receiver != null && receiver == LiveLinkClient.Applier &&
            receiver.MeasurementBound(Pair) && Hash128.Compute(receiver.Session).ToString() == Session;

        static void Before(Camera camera)
        {
            if (!Active(camera) || Mathf.Abs(view.size - 2.5f) > .001f ||
                (view.pivot - new Vector3(-1.5f, 1.5f, 3.1f)).sqrMagnitude > .000001f ||
                Quaternion.Angle(view.rotation, Quaternion.Euler(0, 180, 0)) > .01f) return;
            pending = null;
            ++frame;
            if (stage > 11 || !File.Exists(FileName("arm-" + stage))) return;
            bool inventory = stage == 0 || stage == 11;
            if (inventory && (!receiver.MeasurementIdle() || EditorApplication.timeSinceStartup - lastChange < .75)) return;
            ulong revision = receiver.MeasurementRevision();
            if (!inventory && revision <= previous) return;
            var row = new Record { stage = stage, frame = frame, revision = revision, settled = inventory,
                                   token = Run + "-" + stage };
            foreach (int id in Owners)
            {
                if (!receiver.Objects.TryGetValue(id, out var go) || !go || !go.activeInHierarchy ||
                    !go.TryGetComponent<MeshFilter>(out var filter) || !filter.sharedMesh ||
                    !go.TryGetComponent<MeshRenderer>(out var renderer) || !renderer.enabled) return;
                if (id == 10 && !Corner(filter.sharedMesh, row)) return;
                row.meshes.Add(Identity(filter.sharedMesh));
                if (!inventory) continue;
                foreach (var material in renderer.sharedMaterials)
                {
                    if (!material) return;
                    row.materials.Add(Identity(material));
                    foreach (var property in material.GetTexturePropertyNames())
                    {
                        var texture = material.GetTexture(property);
                        if (texture) row.textures.Add(Identity(texture));
                    }
                }
            }
            if (!inventory || row.textures.Count > 0) pending = row;
        }

        static bool Corner(Mesh mesh, Record row)
        {
            float target = stage < 11 && stage % 2 == 1 ? -1.49f : -1.50f;
            foreach (var v in mesh.vertices)
            {
                if (Mathf.Abs(v.y + 1.5f) > .00001f || Mathf.Abs(v.z + .1f) > .00001f || v.x >= 0) continue;
                if (!(Mathf.Abs(v.x - target) <= .00001f)) return false;
                row.visible_x = v.x;
            }
            return row.visible_x < 0;
        }

        static void After(Camera camera)
        {
            if (pending == null || !Active(camera)) return;
            var row = pending;
            pending = null;
            if (row.revision != receiver.MeasurementRevision() || !receiver.Objects.TryGetValue(10, out var go) ||
                !go || !go.TryGetComponent<MeshRenderer>(out var wall) || !wall.isVisible ||
                !GeometryUtility.TestPlanesAABB(GeometryUtility.CalculateFrustumPlanes(camera), wall.bounds)) return;
            var mesh = go.GetComponent<MeshFilter>().sharedMesh;
            row.visible_x = 0;
            if (!mesh || Identity(mesh) != row.meshes[0] || !Corner(mesh, row)) return;
            Vector3 corner = camera.WorldToViewportPoint(go.transform.TransformPoint(
                new Vector3(row.visible_x, -1.5f, -.1f)));
            if (corner.z <= 0 || corner.x <= 0 || corner.x >= 1 || corner.y <= 0 || corner.y >= 1) return;
            if (row.settled && (!receiver.MeasurementIdle() ||
                !receiver.RecoveryFiles(row.bundlePaths, row.bundleSizes))) return;
            row.rendered = true;
            Publish("frame-" + stage, row);
            previous = row.revision;
            ++stage;
        }
    }
}
