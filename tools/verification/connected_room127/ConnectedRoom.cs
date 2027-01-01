// SPDX-License-Identifier: GPL-2.0-or-later
// Embedded only in the disposable Unity package so this check can see paired ownership.
using System;
using System.IO;
using System.Linq;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using Client = Blendity.LiveLink.LiveLinkClient;

namespace Blendity.LiveLink
{
    public static class ConnectedRoom
    {
        [Serializable] class Request { public string run, pair126; public int stage, port; }
        [Serializable] class Report
        {
            public string run;
            public int stage, pid, opened;
            public Item[] items;
        }
        [Serializable] class Item
        {
            public long id;
            public string name, instance, mesh, guid, binding, material;
            public float[] position, rotation, scale, box, uv, points;
            public int[] triangles;
            public int vertices;
            public float width;
        }

        static string root, token, key, pair;
        static int stage;
        static Request request;
        static double deadline;
        static string FileAt(string name) => Path.Combine(root, name);
        static float[] Values(Vector3 v) => new[] { v.x, v.y, v.z };
#if UNITY_6000_5_OR_NEWER
        static string Identity(UnityEngine.Object obj) => EntityId.ToULong(obj.GetEntityId()).ToString();
#else
        static string Identity(UnityEngine.Object obj) => obj.GetInstanceID().ToString();
#endif
        static void Check(bool ok, string message)
        {
            if (!ok) throw new IOException(message);
        }

        [InitializeOnLoadMethod]
        static void HoldDiscovery()
        {
            if (Application.isBatchMode && !string.IsNullOrEmpty(Environment.GetEnvironmentVariable("ROOM127_RUN")))
                Client.Hold();
        }

        public static void Run()
        {
            root = Environment.GetEnvironmentVariable("ROOM127_ROOT");
            token = Environment.GetEnvironmentVariable("ROOM127_RUN");
            Check(Application.isBatchMode && Guid.TryParseExact(token, "N", out _) &&
                Path.GetFullPath(Application.dataPath) == Path.GetFullPath(FileAt("host/unity/Assets")), "scratch only");
            Client.Hold();
            EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            Check(EditorSceneManager.SaveScene(SceneManager.GetActiveScene(), "Assets/Connected.unity"), "save");
            key = LiveLinkApplier.SceneKey();
            Check(key != "" && !EditorPrefs.HasKey(key), "existing scene key");
            deadline = EditorApplication.timeSinceStartup + 900;
            EditorApplication.update += Tick;
            File.WriteAllText(FileAt("ready"), token);
        }

        static void Finish(int code)
        {
            EditorApplication.update -= Tick;
            Client.Hold();
            if (pair != null && EditorPrefs.GetString(key) == pair) EditorPrefs.DeleteKey(key);
            EditorApplication.Exit(code);
        }

        static void Tick()
        {
            try
            {
                Client.Held = true;
                Check(EditorApplication.timeSinceStartup < deadline && !File.Exists(FileAt("abort")), "timeout");
                if (request == null)
                {
                    var path = FileAt("connect" + stage + ".json");
                    if (!File.Exists(path)) return;
                    request = JsonUtility.FromJson<Request>(File.ReadAllText(path));
                    Check(request.stage == stage && request.run == token && !Client.Busy, "stale connection");
                    if (stage == 0)
                    {
                        pair = request.pair126;
                        EditorPrefs.SetString(key, pair);
                    }
                    Check(pair == request.pair126 && Client.Connect(request.port), "pair changed or connect failed");
                    return;
                }
                var live = Client.Applier;
                Check(Client.Busy, "lost sender " + Client.Status);
                if (live == null || !live.ConnectedRoomReady(pair)) return;
                var report = Observe(live);
                Client.Hold();
                string target = FileAt("capture" + stage + ".json");
                File.WriteAllText(target + ".tmp", JsonUtility.ToJson(report, true));
                File.Move(target + ".tmp", target);
                request = null;
                if (++stage == 2) Finish(0);
            }
            catch (Exception e) { Debug.LogException(e); Finish(1); }
        }

        static Report Observe(LiveLinkApplier live)
        {
            var links = SceneManager.GetActiveScene().GetRootGameObjects()
                .SelectMany(g => g.GetComponentsInChildren<BlendityLink>(true)).ToArray();
            Check(links.Length == live.Objects.Count && links.All(l => live.Objects[l.Id] == l.gameObject),
                "duplicate or missing placement");
            var report = new Report { run = token, stage = stage,
                pid = System.Diagnostics.Process.GetCurrentProcess().Id };
            foreach (string name in new[] { "Connected West", "Connected East" })
            {
                var room = links.Single(l => l.name == name);
                Check(room.transform.parent && room.transform.parent.name == "Smart Combine", "lost compound");
                CheckOpening(room.GetComponent<MeshFilter>());
                ++report.opened;
            }
            report.items = links.Where(l => (l.Id >= 10 && l.Id <= 15) || (l.Id >= 20 && l.Id <= 23))
                .Select(Inspect).ToArray();
            return report;
        }

        // Intersect an X-directed segment across the shared wall with the actual imported triangles.
        static void CheckOpening(MeshFilter filter)
        {
            var points = filter.sharedMesh.vertices.Select(p => filter.transform.TransformPoint(p)).ToArray();
            var indices = filter.sharedMesh.triangles;
            bool Hit(float y, float z)
            {
                var ray = new Vector3(11.8f, y, z);
                for (int i = 0; i < indices.Length; i += 3)
                {
                    var a = points[indices[i]];
                    var b = points[indices[i + 1]] - a;
                    var c = points[indices[i + 2]] - a;
                    var n = Vector3.Cross(b, c);
                    if (Mathf.Abs(n.x) < 1e-8f) continue;
                    var d = ray - a;
                    float u = Vector3.Cross(d, c).x / n.x, v = Vector3.Cross(b, d).x / n.x;
                    float x = a.x + u * b.x + v * c.x;
                    if (u >= 0 && v >= 0 && u + v <= 1 && x >= 11.8f && x <= 12.4f) return true;
                }
                return false;
            }
            Check(!Hit(1, 0) && !Hit(2, .5f) && Hit(1, -.7f) && Hit(1, .7f) && Hit(2.2f, 0), "doorway");
        }

        static Item Inspect(BlendityLink link)
        {
            var t = link.transform;
            var q = t.localRotation;
            var mesh = link.GetComponent<MeshFilter>().sharedMesh;
            var renderer = link.GetComponent<MeshRenderer>();
            var mat = renderer.sharedMaterials.Single();
            Check(renderer.enabled && link.gameObject.activeInHierarchy && mat && mesh, "inactive binding");
            var colliders = link.GetComponentsInChildren<Collider>(true);
            float[] box = Array.Empty<float>();
            if (colliders.Length > 0)
            {
                var c = colliders.Single() as BoxCollider;
                Check(c && c.enabled && c.gameObject.activeInHierarchy && !c.isTrigger &&
                    Vector3.Distance(c.transform.TransformPoint(c.center), t.position) < 1e-5f &&
                    Quaternion.Angle(c.transform.rotation, t.rotation) < .01f &&
                    Vector3.Distance(c.transform.lossyScale, t.lossyScale) < 1e-5f, "box binding");
                box = Values(c.size);
            }
            return new Item { id = link.Id, name = link.name, instance = Identity(link.gameObject),
                mesh = Identity(mesh), guid = AssetDatabase.AssetPathToGUID(AssetDatabase.GetAssetPath(mesh)),
                material = mat.name, binding = Identity(mat), box = box, position = Values(t.localPosition),
                scale = Values(t.localScale), rotation = new[] { q.x, q.y, q.z, q.w },
                vertices = mesh.vertexCount, width = mesh.bounds.size.x,
                points = mesh.vertices.SelectMany(Values).ToArray(), triangles = mesh.triangles,
                uv = mesh.uv.SelectMany(v => new[] { v.x, v.y }).ToArray() };
        }
    }

    public sealed partial class LiveLinkApplier
    {
        double nextRoomDiagnostic;
        internal bool ConnectedRoomReady(string pair)
        {
            if (EditorApplication.timeSinceStartup >= nextRoomDiagnostic)
            {
                nextRoomDiagnostic = EditorApplication.timeSinceStartup + 4;
                Debug.Log("Room verification status " + Client.Status + " catalog " + (catalogRevision != null)
                    + " drained " + Client.Drained(this) + " applied " + string.Join(",", appliedMeshes.Keys)
                    + " objects " + string.Join(",", Objects.Keys));
            }
            if (catalogRevision == null || !Client.Drained(this)) return false;
            // Inventory and an empty socket can precede the worker's final mesh frames.
            // Require fresh delivery in this applier, even when old scene objects survive reconnect.
            if (EditorApplication.isUpdating || EditorApplication.isCompiling) return false;
            foreach (long id in new long[] { 10, 11, 12, 13, 14, 15, 20, 21, 22, 23 })
                if (!appliedMeshes.TryGetValue(id, out var applied) || !applied) return false;
            foreach (var entry in Objects)
                if ((entry.Value.name == "Connected West" || entry.Value.name == "Connected East") &&
                    !appliedMeshes.ContainsKey(entry.Key)) return false;
            if (scope == null || !Current() || scope.Pair != pair || scope.Mode != "protect" ||
                !participants.SetEquals(Objects.Keys)) throw new IOException("incomplete paired snapshot");
            var rows = NativeInventory().Where(r => (r.owner >= 10 && r.owner <= 15) ||
                (r.owner >= 20 && r.owner <= 23)).ToArray();
            if (rows.Length != 4) throw new IOException("duplicate or missing C5 asset");
            foreach (long id in new long[] { 10, 20, 22, 23 })
            {
                var slot = rows.Single(r => r.owner == id && r.level == 0 && !r.superseded);
                var mesh = Objects[id].GetComponent<MeshFilter>().sharedMesh;
                if (!Imported(slot) || AssetDatabase.LoadMainAssetAtPath(slot.Path) != mesh)
                    throw new IOException("unowned C5 source " + id);
            }
            return true;
        }
    }
}
