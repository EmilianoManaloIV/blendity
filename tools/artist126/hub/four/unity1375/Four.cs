// SPDX-License-Identifier: GPL-2.0-or-later
// Compiled beside the staged P4 probe, sharing its native readers and renderer.
using System;
using System.IO;
using System.Linq;
using Blendity.LiveLink;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
#if UNITY_6000_5_OR_NEWER
using RecordedId = System.UInt64;
#else
using RecordedId = System.Int32;
#endif

public static partial class RoomProbe
{
    [Serializable] class Barrier
    {
        public string run = "", phase = "";
        public int port = 0, sender = 0;
    }

    [Serializable] class Observation
    {
        public string run, phase, scene, session, peer, version;
        public int pid, sync, deletes, meshes, textures, materials;
        public Barrier command;
        public Snapshot snapshot;
        public RecordedId[] instances, stairFamily;
        public string[] collision, lighting;
    }

    static readonly string[] phases = {
        "initial", "changed", "reconnect", "deleted", "saved", "reopened", "clean"
    };
    [Serializable] class Startup { public string run; public int pid; }
    static Barrier pending, endpoint;
    static string initialPixels;
    static double reconnectAt;

    public static void Four()
    {
        Initialize();
        string mode = Environment.GetEnvironmentVariable("FOUR_MODE");
        if (Application.unityVersion != "2022.3.22f1") throw new IOException("Wrong Unity version");
        stage = mode == "live" ? 0 : mode == "offline" ? 5 : mode == "clean" ? 6 :
            throw new IOException("Bad mode");
        if (stage == 5)
        {
            RequireOffline();
            EditorSceneManager.OpenScene(Destination, OpenSceneMode.Single);
            RequireOffline();
        }
        deadline = EditorApplication.timeSinceStartup + 2700;
        EditorApplication.update += FourTick;
        Publish(mode + ".ready", JsonUtility.ToJson(new Startup {
            run = run, pid = System.Diagnostics.Process.GetCurrentProcess().Id }));
    }

    static void Stop(int code)
    {
        EditorApplication.update -= FourTick;
        Finish(code);
    }

    static void FourTick()
    {
        try
        {
            if (File.Exists(PathOf("abort")) || EditorApplication.timeSinceStartup >= deadline)
                throw new TimeoutException();
            if (stage == 5) RequireOffline();
            else LiveLinkClient.Held = true;
            if (source != null && (!LiveLinkClient.Busy || LiveLinkClient.Applier != source))
                throw new IOException("Connection lost between barriers");

            if (pending == null)
            {
                string file = PathOf(phases[stage] + ".request.json");
                if (!File.Exists(file)) return;
                pending = JsonUtility.FromJson<Barrier>(File.ReadAllText(file));
                if (pending.run != run || pending.phase != phases[stage])
                    throw new IOException("Stale barrier");
                lastCount = -1;
                if (stage == 5)
                {
                    if (pending.port != 0 || pending.sender != 0) throw new IOException("Offline endpoint");
                    CaptureBarrier();
                    return;
                }
                if (pending.port < 1 || pending.port > 65535 || pending.sender <= 0 ||
                    (endpoint != null && (pending.port != endpoint.port || pending.sender != endpoint.sender)))
                    throw new IOException("Wrong sender");
                endpoint = pending;
                if (stage == 0 || stage == 2 || stage == 6)
                {
                    LiveLinkClient.Hold();
                    source = null;
                    if (stage == 2)
                    {
                        // Yield updates for the relay to drain EOF. Only the Hub can
                        // confirm that the previous relay connection has closed.
                        reconnectAt = EditorApplication.timeSinceStartup + 1;
                        return;
                    }
                    if (!LiveLinkClient.Connect(pending.port)) throw new IOException("Connect failed");
                    return;
                }
            }
            if (reconnectAt > 0)
            {
                RequireOffline();
                if (EditorApplication.timeSinceStartup < reconnectAt) return;
                reconnectAt = 0;
                if (!LiveLinkClient.Connect(pending.port)) throw new IOException("Reconnect failed");
                return;
            }
            if (!LiveLinkClient.Busy) throw new IOException("Sender disconnected");
            source = LiveLinkClient.Applier;
            if (source == null || !source.Bound || Count(source, "sync_end") == 0) return;
            if (stage < 3 && Count(source, "delete") != 0) throw new IOException("Early deletion");
            if (stage >= 3 && (source.Objects.ContainsKey(12) ||
                (stage != 6 && Count(source, "delete") == 0))) return;
            int total = source.Counts.Values.Sum();
            if (lastCount != total) { lastCount = total; return; }
            if (Count(source, "mesh") < 3 || Count(source, "texture") < 4) return;
            foreach (long id in new long[] { 10, 20 })
            {
                if (!source.Objects.TryGetValue(id, out var obj) || !obj) return;
                var filter = obj.GetComponent<MeshFilter>();
                if (!filter || !filter.sharedMesh || (id == 10 && stage >= 3 &&
                    filter.sharedMesh.bounds.max.x > 4.26f)) return;
                var mat = obj.GetComponent<MeshRenderer>().sharedMaterials
                    .FirstOrDefault(m => m && m.name == "Office Ceiling");
                if (!mat || !(mat.mainTexture is Texture2D map)) return;
                string pixels = Pixels(map);
                if (stage == 0) initialPixels = pixels;
                if (stage == 1 && pixels == initialPixels) return;
            }
            CaptureBarrier();
        }
        catch (Exception e) { Debug.LogException(e); Stop(1); }
    }

    static string Lighting(MeshRenderer r)
    {
        var mesh = r.GetComponent<MeshFilter>().sharedMesh;
        return Hierarchy(r.transform) + ":" + r.lightmapIndex + ":" +
            r.lightmapScaleOffset.ToString("R") + ":" +
            string.Join(",", mesh.uv2.Select(v => v.ToString("R")));
    }

    static void Camera40(Camera camera)
    {
        var target = camera.targetTexture;
        var previous = RenderTexture.active;
        var rt = RenderTexture.GetTemporary(640, 360, 24, RenderTextureFormat.ARGB32);
        var pixels = new Texture2D(640, 360, TextureFormat.RGB24, false);
        try
        {
            camera.targetTexture = rt;
            camera.Render();
            RenderTexture.active = rt;
            pixels.ReadPixels(new Rect(0, 0, 640, 360), 0, 0);
            pixels.Apply();
            File.WriteAllBytes(PathOf(stage + "camera40.rgb"), pixels.GetRawTextureData());
            File.WriteAllBytes(PathOf(stage + "camera40.png"), pixels.EncodeToPNG());
        }
        finally
        {
            camera.targetTexture = target;
            RenderTexture.active = previous;
            RenderTexture.ReleaseTemporary(rt);
            UnityEngine.Object.DestroyImmediate(pixels);
        }
    }
    static void CaptureBarrier()
    {
        var scene = SceneManager.GetActiveScene();
        var transforms = scene.GetRootGameObjects()
            .SelectMany(g => g.GetComponentsInChildren<Transform>(true)).ToArray();
        var links = transforms.SelectMany(t => t.GetComponents<BlendityLink>()).ToArray();
        if (source != null && (links.Length != source.Objects.Count ||
            links.Any(l => !source.Objects.TryGetValue(l.Id, out var obj) || obj != l.gameObject)))
            throw new IOException("Scene and receiver disagree");
        if (stage < 3)
            foreach (var t in source.Objects[12].GetComponentsInChildren<Transform>(true))
                family.Add(RecordId(t.gameObject));

        var snapshot = Capture(scene, stage == 5);
        Camera40(links.Single(l => l.Id == 40).GetComponent<Camera>());
        RenderPair(links.Single(l => l.Id == 10).GetComponent<MeshRenderer>());
        var data = new Observation {
            run = run, phase = pending.phase, command = pending, pid = snapshot.pid,
            version = Application.unityVersion, snapshot = snapshot,
            instances = transforms.Select(t => RecordId(t.gameObject)).ToArray(),
            stairFamily = family.ToArray(),
            collision = transforms.SelectMany(t => t.GetComponents<Collider>())
                .Select(c => Hierarchy(c.transform) + ":" + c.GetType().Name + ":" + c.enabled +
                    ":" + c.isTrigger + ":" + c.bounds.ToString("F5")).OrderBy(s => s).ToArray(),
            lighting = links.Select(l => l.GetComponent<MeshRenderer>()).Where(r => r)
                .Select(Lighting).OrderBy(s => s).ToArray()
        };
        if (source != null)
        {
            data.scene = source.Scene;
            data.peer = source.Peer;
            data.session = source.Session;
            data.sync = Count(source, "sync");
            data.deletes = Count(source, "delete");
            data.meshes = Count(source, "mesh");
            data.materials = Count(source, "material");
            data.textures = Count(source, "texture");
        }
        if (stage == 4)
        {
            if (File.Exists(PathOf("unity/" + Destination)) ||
                !EditorSceneManager.SaveScene(scene, Destination)) throw new IOException("Save failed");
            AssetDatabase.SaveAssets();
        }
        if (stage == 4 || stage == 5)
        {
            snapshot.path = scene.path;
            snapshot.sceneGuid = AssetDatabase.AssetPathToGUID(scene.path);
        }
        if (stage == 5) RequireOffline();
        Publish(pending.phase + ".result.json", JsonUtility.ToJson(data, true));
        pending = null;
        if (stage >= 4) Stop(0);
        else stage++;
    }
}
