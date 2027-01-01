// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.IO;
using System.Linq;
using Blendity.LiveLink;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

[InitializeOnLoad]
public static class DecalWorld
{
    static DecalWorld() { LiveLinkClient.Held = true; }

    // The SDK requires a pipeline on the world descriptor only. No blueprint ID.
    static void ConfigureLocalTest(GameObject descriptor)
    {
        var pipeline = LiveLinkApplier.FindType(LiveLinkApplier.PipelineManagerType);
        if (pipeline == null) throw new InvalidOperationException("VRChat pipeline component missing");
        if (!descriptor.GetComponent(pipeline)) descriptor.AddComponent(pipeline);
        var layers = TypeCache.GetTypesDerivedFrom<object>().FirstOrDefault(t => t.Name == "UpdateLayers"
            && t.GetMethod("SetupEditorLayers") != null);
        if (layers == null) return;
        foreach (var pair in new[] { new[] { "AreLayersSetup", "SetupEditorLayers" },
                                    new[] { "IsCollisionLayerMatrixSetup", "SetupCollisionLayerMatrix" } })
            if (layers.GetMethod(pair[0])?.Invoke(null, null) is bool ok && !ok)
                layers.GetMethod(pair[1])?.Invoke(null, null);
    }

    [InitializeOnLoadMethod]
    static void RepairFixture()
    {
        if (Application.isBatchMode || !File.Exists("repair-gallery.once")) return;
        EditorApplication.delayCall += () => {
            var scene = UnityEngine.SceneManagement.SceneManager.GetActiveScene();
            if (scene.path != "Assets/DecalGallery.unity" || scene.isDirty) return;
            var descriptor = GameObject.Find("VRCWorld");
            if (!descriptor || !descriptor.transform.Find("Gallery entrance")) return;
            File.Delete("repair-gallery.once");
            ConfigureLocalTest(descriptor);
            EditorSceneManager.MarkSceneDirty(scene);
            EditorSceneManager.SaveScene(scene);
            Debug.Log("DecalGallery SDK setup completed");
        };
    }

    public static void Create()
    {
        var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
        var client = new LiveLinkApplier();
        var stream = new LiveLinkStream();
        byte[] data = File.ReadAllBytes("place.bin");
        stream.Feed(data, data.Length);
        LiveLinkMessage message;
        while ((message = stream.Next()) != null) client.Apply(message);
        if (stream.PendingBytes != 0) throw new InvalidDataException("Incomplete capture");
        var root = GameObject.Find(LiveLinkApplier.RootName);

        var wall = client.Objects.Values.Single(o => o.name == "Wall");
        if (wall.GetComponent<MeshFilter>().sharedMesh.normals[0].z > 0)
            root.transform.rotation = Quaternion.Euler(0, 180, 0);
        var plaque = client.Objects.Values.Single(o => o.name == "Plaque");
        root.transform.position = new Vector3(0, 1.6f, 0) - (wall.transform.position + plaque.transform.position) * .5f;
        BuildGallery();
        var destination = "Assets/DecalGallery.unity";
        AssetDatabase.SaveAssets();
        if (!EditorSceneManager.SaveScene(scene, destination)) throw new IOException(destination);
        EditorBuildSettings.scenes = new[] { new EditorBuildSettingsScene(destination, true) };
        EditorSceneManager.OpenScene(destination);
        Check(new LiveLinkApplier());
        Preview();
        Debug.Log("PASS VRChat decal scene");
    }

    static Material Finish(string name, Color color)
    {
        var path = "Assets/" + name + ".mat";
        var material = AssetDatabase.LoadAssetAtPath<Material>(path);
        if (material) return material;
        material = new Material(Shader.Find("Standard")) { color = color, name = name };
        material.SetFloat("_Glossiness", .1f);
        AssetDatabase.CreateAsset(material, path);
        return material;
    }

    static void Panel(string name, Vector3 center, Vector3 dimensions, Material finish, bool solid)
    {
        var panel = GameObject.CreatePrimitive(PrimitiveType.Cube);
        panel.name = name;
        panel.transform.position = center;
        panel.transform.localScale = dimensions;
        panel.GetComponent<MeshRenderer>().sharedMaterial = finish;
        if (!solid) UnityEngine.Object.DestroyImmediate(panel.GetComponent<Collider>());
    }

    static void BuildGallery()
    {
        var descriptor = new GameObject("VRCWorld");
        var sceneType = LiveLinkApplier.FindType(LiveLinkApplier.SceneDescriptorType);
        if (sceneType == null) throw new InvalidOperationException("VRChat Worlds SDK missing");
        var vr = descriptor.AddComponent(sceneType);
        ConfigureLocalTest(descriptor);
        var spawn = new GameObject("Gallery entrance").transform;
        spawn.SetParent(descriptor.transform);
        spawn.position = new Vector3(0, .1f, -3.4f);
        sceneType.GetField("spawns").SetValue(vr, new[] { spawn });
        sceneType.GetField("spawnRadius").SetValue(vr, 0f);
        var orientation = sceneType.GetField("spawnOrientation");
        if (Enum.IsDefined(orientation.FieldType, "AlignPlayerWithSpawnPoint"))
            orientation.SetValue(vr, Enum.Parse(orientation.FieldType, "AlignPlayerWithSpawnPoint"));
        var baseFinish = Finish("Slate", new Color(.12f, .18f, .24f));
        var trim = Finish("Brass", new Color(.86f, .59f, .22f));
        var floor = Finish("Stone", new Color(.51f, .55f, .59f));
        Panel("Gallery floor", new Vector3(0, -.1f, -2), new Vector3(10, .2f, 10), floor, true);
        // Keep the central aisle clear for a player capsule.
        foreach (int side in new[] {-1, 1}) {
            Panel("Gallery wall", new Vector3(side * 2.5f, 1.8f, .11f), new Vector3(4, 3.6f, .2f), baseFinish, true);
            Panel("Foot rail", new Vector3(side * 1.72f, .34f, -.02f), new Vector3(2.36f, .035f, .06f), trim, false);
        }
        Panel("Lintel", new Vector3(0, 3, .11f), new Vector3(1, 1.2f, .2f), baseFinish, true);
        Panel("Header", new Vector3(0, 2.86f, -.02f), new Vector3(5.8f, .035f, .06f), trim, false);
        for (int i = -1; i <= 1; i += 2)
            Panel("Divider", new Vector3(i * 2.85f, 1.6f, -.02f), new Vector3(.035f, 2.5f, .06f), trim, false);
        RenderSettings.skybox = null;
        RenderSettings.ambientMode = UnityEngine.Rendering.AmbientMode.Flat;
        RenderSettings.ambientLight = new Color(.65f, .68f, .75f);
        var key = new GameObject("Soft daylight").AddComponent<Light>();
        key.type = LightType.Directional;
        key.intensity = .85f;
        key.transform.rotation = Quaternion.Euler(32, -18, 0);
    }

    static void Check(LiveLinkApplier client)
    {
        var wall = client.Objects.Values.Single(o => o.name == "Wall");
        var plaque = client.Objects.Values.Single(o => o.name == "Plaque");
        var wrap = client.Objects.Values.Single(o => o.name == "Decal mark");
        var surfaces = new[] { wall, plaque, wrap };
        foreach (var item in surfaces)
        {
            var material = item.GetComponent<MeshRenderer>().sharedMaterial;
            if (!material || !item.GetComponent<MeshFilter>().sharedMesh || item.GetComponent<Collider>())
                throw new InvalidOperationException("Invalid imported surface " + item.name);
            Debug.Log(item.name + " " + item.GetComponent<Renderer>().bounds + " " + material.name);
        }
        var over = wrap.GetComponent<MeshRenderer>().sharedMaterial;
        var uv = plaque.GetComponent<MeshRenderer>().sharedMaterial;
        if (over.GetFloat("_Mode") != 2f || uv.GetFloat("_Mode") != 0f || !over.mainTexture || !uv.mainTexture)
            throw new InvalidOperationException("Missing decal materials after reopening");
        Physics.SyncTransforms();
        if (Physics.CapsuleCast(new Vector3(0, .36f, -2), new Vector3(0, 1.55f, -2),
                                .3f, Vector3.forward, 3))
            throw new InvalidOperationException("Gallery doorway is obstructed");
        if (!Physics.Raycast(wall.transform.position + Vector3.back * 3.4f, Vector3.forward, out var hit, 4) ||
            hit.collider.name != "Gallery wall")
            throw new InvalidOperationException("The panel should stop movement behind the decal");
    }

    static void Preview()
    {
        var camera = new GameObject("Preview only").AddComponent<Camera>();
        camera.transform.position = new Vector3(0, 1.6f, -3.4f);
        camera.clearFlags = CameraClearFlags.SolidColor;
        camera.backgroundColor = new Color(.25f, .37f, .5f);
        camera.fieldOfView = 57;
        var output = RenderTexture.GetTemporary(960, 540, 24);
        var prior = RenderTexture.active;
        camera.targetTexture = output;
        camera.Render();
        RenderTexture.active = output;
        var image = new Texture2D(output.width, output.height, TextureFormat.RGB24, false);
        image.ReadPixels(new Rect(0, 0, output.width, output.height), 0, 0);
        File.WriteAllBytes("gallery.png", image.EncodeToPNG());
        foreach (int side in new[] {-1, 1}) {
            camera.transform.position = new Vector3(side * .25f, 1.5f, -1.2f);
            camera.transform.LookAt(new Vector3(side * 1.5f, 1.6f, -.15f));
            camera.Render();
            RenderTexture.active = output;
            image.ReadPixels(new Rect(0, 0, output.width, output.height), 0, 0);
            File.WriteAllBytes("oblique" + side + ".png", image.EncodeToPNG());
        }
        RenderTexture.active = prior;
        camera.targetTexture = null;
        RenderTexture.ReleaseTemporary(output);
        UnityEngine.Object.DestroyImmediate(image);
        UnityEngine.Object.DestroyImmediate(camera.gameObject);

    }
}
