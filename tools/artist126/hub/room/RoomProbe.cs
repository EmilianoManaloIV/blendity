// SPDX-License-Identifier: GPL-2.0-or-later
// Copied into the disposable project's Assets/Editor by smoke.py.
using System;
using System.IO;
using System.Linq;
using System.Collections.Generic;
using Blendity.LiveLink;
using UnityEditor;
using UnityEngine;
using UnityEngine.SceneManagement;
#if UNITY_6000_5_OR_NEWER
using RecordedId = System.UInt64;
#else
using RecordedId = System.Int32;
#endif
using Object = UnityEngine.Object;

public static class RoomProbe
{
    [Serializable] class Request
    {
        public string run = "";
        public int port = 0, sender = 0;
    }

    [Serializable] class Slot
    {
        public string name, pixels = "";
        public int index, up, down, sides, width, height;
    }

    [Serializable] class Item
    {
        public long id;
        public string name, guid, owner;
        public RecordedId instance;
        public int vertices, uv;
        public float minX, maxX;
        public bool visible;
        public Slot[] slots;
    }

    [Serializable] class Report
    {
        public Request request;
        public int pid, epoch, stage, sync, deletes, meshes, textures, materials;
        public string scene, session, peer, ceiling, wall;
        public RecordedId[] stairFamily, instances;
        public Item[] items;
    }

    static string dir, run;
    static int stage, lastCount;
    static double deadline;
    static Request request;
    static LiveLinkApplier source;
    static readonly HashSet<RecordedId> family = new HashSet<RecordedId>();

#if UNITY_6000_5_OR_NEWER
    static RecordedId RecordId(Object obj) => EntityId.ToULong(obj.GetEntityId());
#else
    static RecordedId RecordId(Object obj) => obj.GetInstanceID();
#endif

    static string PathOf(string file) => Path.Combine(dir, file);

    static void Publish(string file, string content)
    {
        File.WriteAllText(PathOf(file + ".tmp"), content);
        File.Move(PathOf(file + ".tmp"), PathOf(file));
    }

    [InitializeOnLoadMethod]
    static void HoldDiscovery()
    {
        if (Application.isBatchMode && !string.IsNullOrEmpty(Environment.GetEnvironmentVariable("ROOM126_DIR")))
            LiveLinkClient.Hold();
    }

    const string Destination = "Assets/Room126.unity";

    [Serializable] class Snapshot
    {
        public string run, path, sceneGuid;
        public int pid;
        public bool offline;
        public Item[] items;
        public string[] hierarchy, scopes, geometry;
    }

    static string Hierarchy(Transform t)
    {
        // Include unlinked helpers, even inactive ones. Sibling order may change.
        return (t.parent ? Hierarchy(t.parent) : "") + "/" + t.name.Length + ":" + t.name;
    }

    static string Geometry(BlendityLink link)
    {
        var filter = link.GetComponent<MeshFilter>();
        if (!filter || !filter.sharedMesh) return "";
        var mesh = filter.sharedMesh;
        using (var stream = new MemoryStream())
        using (var writer = new BinaryWriter(stream))
        {
            foreach (var p in mesh.vertices) { writer.Write(p.x); writer.Write(p.y); writer.Write(p.z); }
            foreach (var uv in mesh.uv) { writer.Write(uv.x); writer.Write(uv.y); }
            for (int slot = 0; slot < mesh.subMeshCount; ++slot)
            {
                var indices = mesh.GetTriangles(slot);
                writer.Write(indices.Length);
                foreach (int index in indices) writer.Write(index);
            }
            return Convert.ToBase64String(stream.ToArray());
        }
    }

    // Scene-embedded materials and textures have no asset GUID before saving.
    // Track their sharing pattern in deterministic link and slot order.
    static string ReferenceKey(Object obj, List<Object> embedded)
    {
        if (!obj) return "none";
        string path = AssetDatabase.GetAssetPath(obj);
        if (!string.IsNullOrEmpty(path) && path != Destination &&
            AssetDatabase.TryGetGUIDAndLocalFileIdentifier(obj, out string guid, out long local))
            return guid + "/" + local;
        int index = embedded.IndexOf(obj);
        if (index < 0) { index = embedded.Count; embedded.Add(obj); }
        return "embedded/" + index;
    }

    static string Ownership(BlendityLink link, List<Object> embedded)
    {
        var value = link.Id + ":" + link.Kind + ":" + link.ProjectScope + ":" +
            link.ArchivedByLink + ":" + Hierarchy(link.transform);
        var renderer = link.GetComponent<MeshRenderer>();
        if (!renderer) return value;
        var materials = renderer.sharedMaterials;
        for (int i = 0; i < materials.Length; i++)
        {
            var mat = materials[i];
            if (!mat || !mat.shader) throw new IOException("Missing material on " + link.name);
            bool owned = link.LinkedMaterials != null && i < link.LinkedMaterials.Length &&
                link.LinkedMaterials[i] == mat;
            bool shader = link.LinkedShaders != null && i < link.LinkedShaders.Length &&
                link.LinkedShaders[i] == mat.shader;
            value += ":" + mat.shader.name + ":" + owned + ":" + shader +
                ":" + ReferenceKey(mat, embedded) + ":" + ReferenceKey(mat.mainTexture, embedded);
        }
        return value;
    }

    static Snapshot Capture(Scene scene, bool offline)
    {
        var transforms = scene.GetRootGameObjects()
            .SelectMany(g => g.GetComponentsInChildren<Transform>(true)).ToArray();
        var links = transforms.Select(t => t.GetComponent<BlendityLink>()).Where(l => l)
            .OrderBy(l => l.Id).ToArray();
        var embedded = new List<Object>();
        return new Snapshot {
            run = run, pid = System.Diagnostics.Process.GetCurrentProcess().Id, offline = offline,
            hierarchy = transforms.Select(t => Hierarchy(t) + ":" + t.localPosition.ToString("F5") +
                t.localRotation.ToString("F5") + t.localScale.ToString("F5"))
                .OrderBy(s => s, StringComparer.Ordinal).ToArray(),
            items = links.Select(Inspect).ToArray(),
            scopes = links.Select(l => Ownership(l, embedded)).ToArray(),
            geometry = links.Select(Geometry).ToArray()
        };
    }

    static void Record(Scene scene, Snapshot snapshot)
    {
        if (scene.path != Destination || scene != SceneManager.GetActiveScene())
            throw new IOException("Wrong persistence scene");
        snapshot.path = scene.path;
        snapshot.sceneGuid = AssetDatabase.AssetPathToGUID(scene.path);
        Publish(snapshot.offline ? "reopened.json" : "saved.json", JsonUtility.ToJson(snapshot, true));
    }

    static void Save()
    {
        var scene = SceneManager.GetActiveScene();
        var before = Capture(scene, false);
        // Keep the applier attached for the receiver's sceneSaving mesh flush.
        if (File.Exists(PathOf("unity/" + Destination)) ||
            !UnityEditor.SceneManagement.EditorSceneManager.SaveScene(scene, Destination))
            throw new IOException("Could not save a new room scene");
        AssetDatabase.SaveAssets();
        Record(scene, before);
    }

    public static void Reopen()
    {
        Initialize();
        RequireOffline();
        var scene = UnityEditor.SceneManagement.EditorSceneManager.OpenScene(
            Destination, UnityEditor.SceneManagement.OpenSceneMode.Single);
        var after = Capture(scene, true);
        RequireOffline();
        Record(scene, after);
    }

    static void RequireOffline()
    {
        if (!LiveLinkClient.Held || LiveLinkClient.Busy || LiveLinkClient.Applier != null)
            throw new IOException("Offline discovery was not held");
    }

    static void Initialize()
    {
        dir = Environment.GetEnvironmentVariable("ROOM126_DIR");
        if (!Application.isBatchMode || string.IsNullOrEmpty(dir) ||
            Path.GetFullPath(Application.dataPath) != Path.GetFullPath(PathOf("unity/Assets")))
            throw new InvalidOperationException("Requires a new room smoke project");
        run = File.ReadAllText(PathOf("run"));
        LiveLinkClient.Hold();
    }

    public static void Run()
    {
        Initialize();
        deadline = EditorApplication.timeSinceStartup + 360;
        EditorApplication.update += Tick;
        Publish("ready", run);
    }

    static void Tick()
    {
        try
        {
            // Watch runs before us. Opened clears this session flag, so restore it
            // before the socket reader can disconnect and Watch can discover another port.
            LiveLinkClient.Held = true;
            double now = EditorApplication.timeSinceStartup;
            if (now >= deadline || File.Exists(PathOf("abort"))) throw new TimeoutException();
            if (request == null)
            {
                if (LiveLinkClient.Busy) throw new IOException("Unexpected connection");
                string file = PathOf("connect" + stage + ".json");
                if (!File.Exists(file)) return;
                request = JsonUtility.FromJson<Request>(File.ReadAllText(file));
                if (request.run != run || !LiveLinkClient.Connect(request.port))
                    throw new IOException("Wrong run or failed connection");
                lastCount = -1;
                return;
            }
            var a = LiveLinkClient.Applier;
            if (!LiveLinkClient.Busy || (source != null && source != a))
                throw new IOException("Requested connection lost or replaced");
            if (a == null) return; // Connect is asynchronous.
            source = a;
            if (!a.Bound || Count(a, "sync_end") == 0) return;
            if (stage < 2 && Count(a, "delete") > 0)
                throw new IOException("Deletion preceded capture. Increase --frames on a new trial.");
            if (stage == 2 && (a.Objects.ContainsKey(12) || Count(a, "delete") == 0)) return;
            if (!Ready(a)) return;
            // Wait one update with the complete state, independent of machine frame rate.
            int total = a.Counts.Values.Sum();
            if (total != lastCount) { lastCount = total; return; }
            var report = Observe(a);
            if (stage == 0) { LiveLinkClient.Hold(); request = null; source = null; }
            Publish(stage + ".json", JsonUtility.ToJson(report, true));
            if (stage == 2 && Environment.GetEnvironmentVariable("ROOM126_PERSIST") == "1")
                Save();
            if (++stage == 3) Finish(0);
        }
        catch (Exception e) { Debug.LogException(e); Finish(1); }
    }

    static bool Ready(LiveLinkApplier a)
    {
        if (Count(a, "texture") < (stage == 0 ? 3 : 4) || Count(a, "mesh") < 3) return false;
        foreach (long id in new long[] { 10, 20, 30 })
        {
            if (!a.Objects.TryGetValue(id, out var obj) || !obj) return false;
            var filter = obj.GetComponent<MeshFilter>();
            var mesh = filter ? filter.sharedMesh : null;
            var renderer = obj.GetComponent<MeshRenderer>();
            if (!mesh || !renderer || mesh.subMeshCount == 0) return false;
            if (id == 30) continue;
            var mats = renderer.sharedMaterials;
            if (!mats.Any(m => m && m.name.StartsWith("Room Walls") && m.mainTexture)) return false;
            if (!mats.Any(m => m && m.name == "Office Ceiling" && (stage == 0 || m.mainTexture))) return false;
            if (id == 10 && stage == 2 && mesh.bounds.max.x > 4.26f) return false;
        }
        return true;
    }

    static void Finish(int code)
    {
        EditorApplication.update -= Tick;
        LiveLinkClient.Hold();
        EditorApplication.Exit(code);
    }

    static int Count(LiveLinkApplier a, string key) => a.Counts.TryGetValue(key, out var n) ? n : 0;

    static Report Observe(LiveLinkApplier a)
    {
        var transforms = SceneManager.GetActiveScene().GetRootGameObjects()
            .SelectMany(g => g.GetComponentsInChildren<Transform>(true)).ToArray();
        var links = transforms.Select(t => t.GetComponent<BlendityLink>()).Where(l => l).ToArray();
        if (links.Length != a.Objects.Count ||
            links.Any(l => !a.Objects.TryGetValue(l.Id, out var obj) || obj != l.gameObject))
            throw new IOException("Scene and receiver ownership disagree");
        if (stage < 2)
            foreach (var child in a.Objects[12].GetComponentsInChildren<Transform>(true))
                family.Add(RecordId(child.gameObject));

        var report = new Report {
            pid = System.Diagnostics.Process.GetCurrentProcess().Id, request = request,
            ceiling = Reference("ceiling"), wall = Reference("wall"),
            stage = stage, epoch = stage == 0 ? 1 : 2, scene = a.Scene, session = a.Session, peer = a.Peer,
            sync = Count(a, "sync"), deletes = Count(a, "delete"), meshes = Count(a, "mesh"),
            materials = Count(a, "material"), textures = Count(a, "texture"),
            instances = transforms.Select(t => RecordId(t.gameObject)).ToArray(),
            stairFamily = family.ToArray(), items = links.Select(Inspect).ToArray()
        };
        if (stage > 0) RenderPair(a.Objects[10].GetComponent<MeshRenderer>());
        return report;
    }

    static Item Inspect(BlendityLink link)
    {
        var item = new Item { id = link.Id, name = link.name, instance = RecordId(link.gameObject) };
        var filter = link.GetComponent<MeshFilter>();
        var mesh = filter ? filter.sharedMesh : null;
        var renderer = link.GetComponent<MeshRenderer>();
        if (!mesh || !renderer) return item;
        item.guid = AssetDatabase.AssetPathToGUID(AssetDatabase.GetAssetPath(mesh));
        item.owner = link.MeshAssetGuid(0);
        item.visible = renderer.enabled && renderer.gameObject.activeInHierarchy;
        item.vertices = mesh.vertexCount;
        item.minX = mesh.bounds.min.x;
        item.maxX = mesh.bounds.max.x;
        item.uv = mesh.uv.Length;
        var mats = renderer.sharedMaterials;
        if (mats.Length != mesh.subMeshCount) throw new IOException("Material count mismatch");
        item.slots = mats.Select((m, i) => InspectSlot(m, mesh, i)).ToArray();
        return item;
    }

    static Slot InspectSlot(Material mat, Mesh mesh, int index)
    {
        var slot = new Slot { index = index, name = mat ? mat.name : "" };
        var tri = mesh.GetTriangles(index);
        var v = mesh.vertices;
        for (int i = 0; i < tri.Length; i += 3)
        {
            Vector3 p = v[tri[i]];
            float y = Vector3.Cross(v[tri[i+1]] - p, v[tri[i+2]] - p).normalized.y;
            if (y > .99f) slot.up++;
            else if (y < -.99f) slot.down++;
            else slot.sides++;
        }
        if (mat && mat.mainTexture is Texture2D tex)
        {
            slot.width = tex.width;
            slot.height = tex.height;
            slot.pixels = Pixels(tex);
        }
        return slot;
    }

    static string Reference(string role)
    {
        var tex = new Texture2D(2, 2);
        try
        {
            if (!tex.LoadImage(File.ReadAllBytes(PathOf("source/Assets/room/" + role + "/albedo.png"))))
                throw new IOException("Invalid source map");
            return Pixels(tex);
        }
        finally { Object.DestroyImmediate(tex); }
    }

    static string Pixels(Texture2D tex)
    {
        var bytes = new List<byte>();
        foreach (var p in tex.GetPixels32())
        {
            bytes.Add(p.r); bytes.Add(p.g); bytes.Add(p.b); bytes.Add(p.a);
        }
        return Convert.ToBase64String(bytes.ToArray());
    }

    static void RenderPair(MeshRenderer room)
    {
        var mats = room.sharedMaterials;
        int i = Array.FindIndex(mats, m => m && m.name == "Office Ceiling");
        var flat = new Material(mats[i]) { mainTexture = null };
        var camera = new GameObject("Probe").AddComponent<Camera>();
        var rt = RenderTexture.GetTemporary(128, 128, 24, RenderTextureFormat.ARGB32);
        var previous = RenderTexture.active;
        var pixels = new Texture2D(128, 128, TextureFormat.RGB24, false);
        try
        {
            camera.enabled = false;
            camera.targetTexture = rt;
            camera.transform.position = new Vector3(0, 1.75f, 0);
            camera.transform.rotation = Quaternion.LookRotation(Vector3.up, Vector3.forward);
            camera.clearFlags = CameraClearFlags.SolidColor;
            camera.backgroundColor = Color.black;
            camera.fieldOfView = 50;
            foreach (string mode in new[] { "actual", "flat" })
            {
                if (mode == "flat")
                {
                    var copy = (Material[])mats.Clone();
                    copy[i] = flat;
                    room.sharedMaterials = copy;
                }
                camera.Render();
                RenderTexture.active = rt;
                pixels.ReadPixels(new Rect(0, 0, 128, 128), 0, 0);
                pixels.Apply();
                File.WriteAllBytes(PathOf(stage + mode + ".rgb"), pixels.GetRawTextureData());
                File.WriteAllBytes(PathOf(stage + mode + ".png"), pixels.EncodeToPNG());
            }
        }
        finally
        {
            room.sharedMaterials = mats;
            camera.targetTexture = null;
            RenderTexture.active = previous;
            RenderTexture.ReleaseTemporary(rt);
            Object.DestroyImmediate(camera.gameObject);
            Object.DestroyImmediate(flat);
            Object.DestroyImmediate(pixels);
        }
    }
}
