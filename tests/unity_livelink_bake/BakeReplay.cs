// SPDX-License-Identifier: GPL-2.0-or-later
// Scratch-only Unity fixture. See README.md beside this file.
using System;
using System.IO;
using System.Linq;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using Blendity.LiveLink;

[InitializeOnLoad]
public static class BakeReplay
{
    const string ScenePath = "Assets/VerifiedBake.unity";
    static readonly string Input = Environment.GetEnvironmentVariable("BLENDITY_BAKE_REPLAY_DIR");
    static LiveLinkMessage firstMesh;
    static MeshRenderer Target => GameObject.Find("BakeTarget").GetComponent<MeshRenderer>();
    static void Require(bool ok, string message) { if (!ok) throw new Exception(message); }

    static BakeReplay()
    {
        if (!File.Exists(".blendity-smoke-project") || string.IsNullOrEmpty(Input)) return;
        LiveLinkClient.Hold();
        EditorApplication.delayCall += Start;
    }

    static byte[] Read(string name) { return File.ReadAllBytes(Path.Combine(Input, name)); }
    static void Replay(LiveLinkApplier applier, string phase)
    {
        var data = Read(phase + ".bin");
        var stream = new LiveLinkStream();
        stream.Feed(data, data.Length);
        for (var m = stream.Next(); m != null; m = stream.Next())
        {
            if (phase == "first" && m.Type == "mesh" && m.Json.ContainsKey("lightmap")) firstMesh = m;
            applier.Apply(m);
        }
        Require(stream.PendingBytes == 0, phase + " truncated capture");
        applier.FlushMeshAssets();
    }

    static Light DirectLight()
    {
        var root = GameObject.Find(LiveLinkApplier.RootName);
        return root.GetComponentsInChildren<Light>(true).Single(l => l.name == "Directional Light");
    }

    static void VerifyOccupiedTarget()
    {
        EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
        var applier = new LiveLinkApplier();
        Replay(applier, "sync");
        var target = Target;
        var filter = target.GetComponent<MeshFilter>();
        var nativeMesh = UnityEngine.Object.Instantiate(filter.sharedMesh);
        filter.sharedMesh = nativeMesh;
        var chart = Enumerable.Range(0, nativeMesh.vertexCount)
            .Select(i => new Vector2((i + 1f) / (nativeMesh.vertexCount + 2f), 0.3125f)).ToArray();
        nativeMesh.uv2 = chart;
        var nativePage = new Texture2D(2, 2);
        var transform = new Vector4(0.5f, 0.25f, 0.125f, 0.375f);
        LightmapSettings.lightmapsMode = LightmapsMode.NonDirectional;
        LightmapSettings.lightmaps = new[] {new LightmapData {lightmapColor = nativePage}};
        target.lightmapIndex = 0;
        target.lightmapScaleOffset = transform;
        Replay(applier, "first");
        Require(target.lightmapIndex == 0 && LightmapSettings.lightmaps[0].lightmapColor == nativePage,
                "occupied target lost native page");
        Require(target.lightmapScaleOffset.Equals(transform), "occupied target scale/offset changed");
        Require(filter.sharedMesh.uv2.SequenceEqual(chart), "occupied target chart changed");
        Require(DirectLight().enabled, "refused bind disabled direct light");
    }

    static string Inspect(string phase)
    {
        Require(DirectLight().enabled && DirectLight().bakingOutput.isBaked && DirectLight().bakingOutput.lightmapBakeType == LightmapBakeType.Mixed && DirectLight().bakingOutput.mixedLightingMode == MixedLightingMode.Subtractive, phase + " baked direct light still enabled");
        var renderer = Target;
        var maps = LightmapSettings.lightmaps;
        Require((uint)renderer.lightmapIndex < maps.Length, phase + " renderer unbound");
        Require(renderer.lightmapScaleOffset == new Vector4(1,1,0,0), phase + " renderer scale/offset");
        var page = maps[renderer.lightmapIndex].lightmapColor;
        string path = AssetDatabase.GetAssetPath(page);
        Require(path.StartsWith("Assets/Blendity Live Link/Lightmaps/") && File.Exists(path), phase + " page path");
        var rgb = Read(phase + ".rgb");
        var colors = page.GetPixels();
        Require(colors.Length * 12 == rgb.Length, phase + " pixel count");
        for (int i = 0; i < colors.Length; i++)
            for (int k = 0; k < 3; k++)
                Require(colors[i][k] == BitConverter.ToSingle(rgb, i * 12 + 4 * k), phase + " HDR pixel " + i);
        var mesh = renderer.GetComponent<MeshFilter>().sharedMesh;
        var pos = mesh.vertices;
        var uv = mesh.uv2;
        var indices = mesh.triangles;
        var corners = Read(phase + ".corners");
        Require(corners.Length == indices.Length * 20 && uv.Length == pos.Length, phase + " chart size");
        using (var reader = new BinaryReader(new MemoryStream(corners)))
            foreach (int v in indices)
            {
                var p = new Vector3(reader.ReadSingle(), reader.ReadSingle(), reader.ReadSingle());
                var t = new Vector2(reader.ReadSingle(), reader.ReadSingle());
                Require((pos[v]-p).sqrMagnitude < 1e-10f && (uv[v]-t).sqrMagnitude < 1e-10f, phase + " chart correspondence");
            }
        return AssetDatabase.AssetPathToGUID(path);
    }

    static void Start()
    {
        if (EditorApplication.isCompiling || EditorApplication.isUpdating) { EditorApplication.delayCall += Start; return; }
        try
        {
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            var other = new GameObject("Unrelated").AddComponent<MeshRenderer>();
            var sentinel = new Texture2D(2, 2);
            LightmapSettings.lightmapsMode = LightmapsMode.NonDirectional;
            LightmapSettings.lightmaps = new[] {new LightmapData {lightmapColor = sentinel}};
            other.lightmapIndex = 0;
            Action preserved = () => Require(other.lightmapIndex == 0 && LightmapSettings.lightmaps[0].lightmapColor == sentinel, "unrelated slot replaced");
            var a = new LiveLinkApplier();
            // A malformed page must fail before a payload-sized allocation or asset write.
            var oversized = System.Text.Encoding.UTF8.GetBytes("{\"t\":\"lightmap\",\"bin\":50331649}\n");
            var malformed = new LiveLinkStream();
            malformed.Feed(oversized, oversized.Length);
            bool rejected = false;
            try { malformed.Next(); } catch (FormatException) { rejected = true; }
            Require(rejected, "oversized page accepted");
            Replay(a, "sync");
            Require(DirectLight().enabled, "direct light disabled before bake");
            Replay(a, "first");
            string original = Inspect("first");
            preserved();
            Replay(a, "rebake");
            string brighter = Inspect("rebake");
            Require(brighter != original, "rebake kept old pixels");
            preserved();
            string[] files = Directory.GetFiles("Assets/Blendity Live Link/Lightmaps").OrderBy(x => x).ToArray();
            a = new LiveLinkApplier();
            Replay(a, "reconnect");
            Require(Inspect("rebake") == brighter && files.SequenceEqual(Directory.GetFiles("Assets/Blendity Live Link/Lightmaps").OrderBy(x => x)), "reconnect duplicated assets");
            preserved();
            Replay(a, "stale");
            Require(firstMesh != null, "missing delayed mesh");
            a.Apply(firstMesh);
            Require((uint)Target.lightmapIndex >= LightmapSettings.lightmaps.Length, "stale mesh rebound");
            preserved();
            Replay(a, "moved");
            string moved = Inspect("moved");
            preserved();
            Require(EditorSceneManager.SaveScene(scene, ScenePath), "save");
            EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            EditorUtility.UnloadUnusedAssetsImmediate();
            EditorSceneManager.OpenScene(ScenePath, OpenSceneMode.Single);
            Require(Inspect("moved") == moved, "reopened asset identity");
            a = new LiveLinkApplier();
            Replay(a, "clear");
            Require((uint)Target.lightmapIndex >= LightmapSettings.lightmaps.Length, "clear retained renderer binding");
            Require(DirectLight().enabled && !DirectLight().bakingOutput.isBaked, "clear did not restore direct light");
            EditorSceneManager.OpenScene(ScenePath, OpenSceneMode.Single);
            var nativeSun = DirectLight();
            nativeSun.bakingOutput = new LightBakingOutput { isBaked=true, lightmapBakeType=LightmapBakeType.Baked };
            Target.lightmapIndex = -1;
            var restore = typeof(LiveLinkApplier).GetMethod("RestorePages", System.Reflection.BindingFlags.Static | System.Reflection.BindingFlags.NonPublic);
            restore.Invoke(null,new object[]{SceneManager.GetActiveScene()});
            Require((uint)Target.lightmapIndex >= LightmapSettings.lightmaps.Length && nativeSun.bakingOutput.lightmapBakeType == LightmapBakeType.Baked, "restore displaced Unity's bake");
            VerifyOccupiedTarget();
            File.WriteAllText("final-pass.txt", Application.unityVersion + " PASS");
            EditorApplication.delayCall += BakeLightRender.Run;
        }
        catch (Exception e)
        {
            File.WriteAllText("final-error.txt", e.ToString());
            EditorApplication.Exit(1);
        }
    }
}
