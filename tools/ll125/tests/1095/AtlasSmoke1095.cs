// SPDX-License-Identifier: GPL-2.0-or-later
// In a new disposable Built-in or URP project with the package installed, copy to
// Assets/Editor and invoke -batchmode -executeMethod AtlasSmoke1095.Run -quit.
// Leaves the scene and generated assets for player inspection. Never run in a user project.
using System;
using System.Collections.Generic;
using System.IO;
using System.Text;
using Blendity.LiveLink;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;

public static class AtlasSmoke1095
{
    static void Check(bool ok, string reason)
    {
        if (!ok) throw new InvalidOperationException(reason);
    }

    static byte[] Triangle()
    {
        const string json = @"{""asset"":{""version"":""2.0""},""buffers"":[{""byteLength"":72}],
          ""bufferViews"":[{""buffer"":0,""byteLength"":36},{""buffer"":0,""byteOffset"":36,""byteLength"":24},
          {""buffer"":0,""byteOffset"":60,""byteLength"":12}],
          ""accessors"":[{""bufferView"":0,""componentType"":5126,""count"":3,""type"":""VEC3"",""min"":[0,0,0],""max"":[1,1,0]},
          {""bufferView"":1,""componentType"":5126,""count"":3,""type"":""VEC2""},
          {""bufferView"":2,""componentType"":5125,""count"":3,""type"":""SCALAR""}],
          ""meshes"":[{""primitives"":[{""attributes"":{""POSITION"":0,""TEXCOORD_1"":1},""indices"":2}]}]}";
        var bytes = Encoding.ASCII.GetBytes(json.PadRight((json.Length + 3) & ~3));
        using (var stream = new MemoryStream())
        using (var writer = new BinaryWriter(stream))
        {
            writer.Write(0x46546C67);
            writer.Write(2);
            writer.Write(28 + bytes.Length + 72);
            writer.Write(bytes.Length);
            writer.Write(0x4E4F534A);
            writer.Write(bytes);
            writer.Write(72);
            writer.Write(0x004E4942);
            foreach (float f in new float[] { 0,0,0, 1,0,0, 0,1,0, .25f,.75f, .75f,.75f, .25f,.25f })
                writer.Write(f);
            writer.Write(0);
            writer.Write(1);
            writer.Write(2);
            return stream.ToArray();
        }
    }

    static void Send(LiveLinkApplier receiver, string json, byte[] bin = null)
    {
        receiver.Apply(new LiveLinkMessage { Json = (Dictionary<string, object>)MiniJson.Parse(json), Bin = bin });
    }

    static void Import(LiveLinkApplier receiver, string ids)
    {
        var pixels = new byte[24];
        Buffer.BlockCopy(new float[] { 2,0,0, 0,1,0 }, 0, pixels, 0, pixels.Length);
        Send(receiver, @"{""t"":""lightmap"",""page"":""1"",""width"":1,""height"":2,""directLights"":" + ids + "}", pixels);
        Send(receiver, @"{""t"":""lightmapbind"",""id"":7,""page"":""1"",""binding"":""a""}");
        Send(receiver, @"{""t"":""mesh"",""id"":7,""lightmap"":""1"",""binding"":""a"",""verts"":3}", Triangle());
    }

    static void Verify(LiveLinkApplier receiver)
    {
        var link = receiver.Objects[7].GetComponent<BlendityLink>();
        var renderer = link.GetComponent<MeshRenderer>();
        var maps = LightmapSettings.lightmaps;
        Check(link.BakedPage && (uint)renderer.lightmapIndex < maps.Length &&
            maps[renderer.lightmapIndex].lightmapColor == link.BakedPage, "linked page missing");
        Check(link.BakedPage.format == TextureFormat.RGBAFloat &&
            link.BakedPage.GetPixel(0, 0) == new Color(2, 0, 0, 1) &&
            link.BakedPage.GetPixel(0, 1) == Color.green, "HDR or orientation");
        Check(link.BakedMesh == link.GetComponent<MeshFilter>().sharedMesh &&
            link.BakedMesh.uv2[0] == new Vector2(.25f, .25f) &&
            link.BakedMesh.uv2[2] == new Vector2(.25f, .75f), "UV2 mismatch");
        var sun = receiver.Objects[8].GetComponent<Light>();
        Check(sun.enabled && sun.bakingOutput.isBaked && sun.bakingOutput.lightmapBakeType == LightmapBakeType.Mixed &&
            sun.bakingOutput.mixedLightingMode == MixedLightingMode.Subtractive, "sun not isolated");
    }

    public static void Run()
    {
        const string path = "Assets/Atlas1095.unity";
        Check(Application.isBatchMode && !File.Exists(path) && !Directory.Exists("Assets/Blendity Live Link") &&
            SceneManager.sceneCount == 1 && !SceneManager.GetActiveScene().isDirty && !Lightmapping.isRunning,
            "Run only in a new disposable batch project");
        LiveLinkClient.Hold();
        var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
        var receiver = new LiveLinkApplier();
        Send(receiver, @"{""t"":""object"",""id"":7,""name"":""Receiver"",""kind"":""mesh"",""static"":true}");
        var mesh = receiver.Objects[7].GetComponent<BlendityLink>();
        var renderer = mesh.GetComponent<MeshRenderer>();
        Import(receiver, "[8]");
        Check(!mesh.BakedPage, "unresolved sun accepted");
        bool rejected = false;
        try { Import(receiver, "[1.5]"); }
        catch (FormatException) { rejected = true; }
        Check(rejected, "fractional light ID accepted");

        var local = new Vector4(.5f, .5f, .25f, 0);
        renderer.lightmapScaleOffset = local;
        Import(receiver, "[]");
        Check(!mesh.BakedPage && renderer.lightmapScaleOffset == local, "overwrote local scale/offset");
        renderer.lightmapScaleOffset = new Vector4(1, 1, 0, 0);
        LightmapSettings.lightmapsMode = LightmapsMode.NonDirectional;
        LightmapSettings.lightmaps = new[] { new LightmapData { lightmapColor = Texture2D.whiteTexture } };
        renderer.lightmapIndex = 0;
        Import(receiver, "[]");
        Check(!mesh.BakedPage && renderer.lightmapIndex == 0 &&
            LightmapSettings.lightmaps[0].lightmapColor == Texture2D.whiteTexture, "native slot overwritten");
        renderer.lightmapIndex = -1;
        LightmapSettings.lightmaps = Array.Empty<LightmapData>();
        Send(receiver, @"{""t"":""object"",""id"":8,""kind"":""light"",""name"":""Sun""}");
        Send(receiver, @"{""t"":""light"",""id"":8,""type"":""directional"",""intensity"":1}");
        Import(receiver, "[8]");
        Verify(receiver);
        Check(EditorSceneManager.SaveScene(scene, path), "save failed");
        EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
        EditorSceneManager.OpenScene(path, OpenSceneMode.Single);
        receiver = new LiveLinkApplier();
        Verify(receiver);
        Import(receiver, "[8]");
        Verify(receiver);
        renderer = receiver.Objects[7].GetComponent<MeshRenderer>();
        renderer.lightmapScaleOffset = local;
        Import(receiver, "[8]");
        Check(renderer.lightmapScaleOffset == local && (uint)renderer.lightmapIndex >= LightmapSettings.lightmaps.Length &&
            !receiver.Objects[8].GetComponent<Light>().bakingOutput.isBaked, "direct page retained with realtime sun");

        var source = UnityEngine.Object.Instantiate(receiver.Objects[7].GetComponent<MeshFilter>().sharedMesh);
        source.uv2 = null;
        const string clonePath = "Assets/Atlas1095Clone.asset";
        Check(!File.Exists(clonePath), "clone fixture already exists");
        var stage = typeof(NativeBake).GetMethod("StageMesh",
            System.Reflection.BindingFlags.NonPublic | System.Reflection.BindingFlags.Static);
        var clone = (Mesh)stage.Invoke(null, new object[] { source, clonePath });
        Check(clone != source && source.uv2.Length == 0 && clone.uv2.Length == clone.vertexCount &&
            AssetDatabase.LoadAssetAtPath<Mesh>(clonePath) == clone, "missing or destructive UV2 generation");
        UnityEngine.Object.DestroyImmediate(source);
        Debug.Log("1095 legacy HDR, UV2, Mixed output, protections, reopen and rebind passed");
    }
}
