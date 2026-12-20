// SPDX-License-Identifier: GPL-2.0-or-later
// Scratch-only Unity fixture. See README.md beside this file.
﻿using System;
using System.IO;
using System.Linq;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.Rendering;
using Blendity.LiveLink;


public static class BakeLightRender
{
    static readonly string Input = Environment.GetEnvironmentVariable("BLENDITY_BAKE_REPLAY_DIR");
    static Camera cam;
    static Texture2D reader;
    static RenderTexture rt;
    static LiveLinkApplier applier;
    static void Check(bool ok, string message) { if (!ok) throw new Exception(message); }
    static void Replay(string phase)
    {
        byte[] b = File.ReadAllBytes(Path.Combine(Input, phase + ".bin"));
        var stream = new LiveLinkStream();
        stream.Feed(b,b.Length);
        for (var m = stream.Next(); m != null; m = stream.Next()) applier.Apply(m);
        Check(stream.PendingBytes == 0, "truncated " + phase);
        applier.FlushMeshAssets();
    }
    static Vector2 Sample(string label)
    {
        cam.Render();
        var old = RenderTexture.active;
        RenderTexture.active = rt;
        reader.ReadPixels(new Rect(0,0,256,128),0,0);
        reader.Apply();
        RenderTexture.active = old;
        float left = 0, right = 0;
        for (int i=-5; i<=5; i++) for (int j=-5; j<=5; j++)
        {
            left += reader.GetPixel(64+i,64+j).grayscale;
            right += reader.GetPixel(192+i,64+j).grayscale;
        }
        Vector2 value = new Vector2(left/121,right/121);
        Debug.Log(label+" baked="+value.x+" unbaked="+value.y);
        return value;
    }
    public static void Run()
    {
        if (!File.Exists(".blendity-smoke-project") || string.IsNullOrEmpty(Input)) return;
        if (EditorApplication.isCompiling || EditorApplication.isUpdating) { EditorApplication.delayCall += Run; return; }
        try
        {
            Check(SystemInfo.graphicsDeviceType != GraphicsDeviceType.Null && !GraphicsSettings.currentRenderPipeline, "Built-in graphics required");
            EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            applier = new LiveLinkApplier();
            Replay("sync");
            var sun = GameObject.Find("Directional Light").GetComponent<Light>();
            var other = new GameObject("Unrelated").AddComponent<Light>();
            other.intensity = 0;
            var before = other.bakingOutput;
            var original = sun.bakingOutput;
            Replay("first");
            var target = GameObject.Find("BakeTarget").GetComponent<MeshRenderer>();
            Check((uint)target.lightmapIndex < LightmapSettings.lightmaps.Length, "no baked target");
            var mode = sun.bakingOutput;
            Check(sun.enabled && mode.isBaked && mode.lightmapBakeType == LightmapBakeType.Mixed &&
                mode.mixedLightingMode == MixedLightingMode.Subtractive, "baked sun output");
            Check(other.enabled && before.Equals(other.bakingOutput),"unrelated light changed");
            sun.shadows = LightShadows.None;
            foreach (var r in UnityEngine.Object.FindObjectsOfType<Renderer>()) if (r != target) r.enabled = false;
            RenderSettings.ambientMode = AmbientMode.Flat;
            RenderSettings.ambientLight = Color.black;
            RenderSettings.reflectionIntensity = 0;
            RenderSettings.fog = false;
            var mat = new Material(Shader.Find("Standard"));
            mat.color = new Color(.25f,.25f,.25f);
            mat.SetFloat("_Glossiness",0);
            target.sharedMaterial = mat;
            target.shadowCastingMode = ShadowCastingMode.Off;
            target.lightProbeUsage = LightProbeUsage.Off;
            var control = GameObject.CreatePrimitive(PrimitiveType.Cube);
            var cr = control.GetComponent<MeshRenderer>();
            cr.sharedMaterial = mat;
            cr.shadowCastingMode = ShadowCastingMode.Off;
            cr.lightProbeUsage = LightProbeUsage.Off;
            var bounds = target.bounds;
            float span = Mathf.Max(bounds.size.x,bounds.size.z)*1.5f;
            control.transform.localScale = bounds.size;
            control.transform.position = bounds.center + Vector3.right*span;
            Check((uint)cr.lightmapIndex >= LightmapSettings.lightmaps.Length, "control lightmapped");
            cam = new GameObject("Readback").AddComponent<Camera>();
            cam.enabled = false;
            cam.transform.position = bounds.center + Vector3.right*(span/2) + Vector3.up*(bounds.size.y + 5);
            cam.transform.rotation = Quaternion.LookRotation(Vector3.down,Vector3.forward);
            cam.orthographic = true;
            cam.orthographicSize = span/2;
            cam.clearFlags = CameraClearFlags.SolidColor;
            cam.backgroundColor = Color.black;
            cam.allowHDR = true;
            cam.renderingPath = RenderingPath.Forward;
            rt = new RenderTexture(256,128,24, RenderTextureFormat.ARGBFloat,RenderTextureReadWrite.Linear);
            cam.targetTexture = rt;
            reader = new Texture2D(256,128,TextureFormat.RGBAFloat,false,true);
            Sample("warm");
            var mixed = Sample("bridge");
            sun.enabled = false;
            var off = Sample("sun off");
            sun.enabled = true;
            sun.bakingOutput = original;
            var doubled = Sample("forced realtime");
            sun.bakingOutput = mode;
            Replay("clear");
            var clear = Sample("after clear");
            Check(sun.enabled && original.Equals(sun.bakingOutput) && before.Equals(other.bakingOutput),"clear state");
            Check(mixed.x > .01f && mixed.y > off.y+.01f,"no baked or dynamic direct contribution");
            Check(doubled.x > off.x+.01f,"insensitive comparison");
            Check(Mathf.Abs(mixed.x-off.x) < (doubled.x-off.x)*.1f+.002f,"double direct lighting");
            Check(Mathf.Abs(mixed.y-doubled.y) < doubled.y*.1f+.002f,"dynamic control lost direct lighting");
            Check(clear.x > .01f && clear.y > .01f, "clear lost realtime light");
            File.WriteAllText("final-light-pass.txt",Application.unityVersion+" PASS");
            Debug.Log("BLENDITY BAKED LIGHT RENDER PASSED");
            EditorApplication.Exit(0);
        }
        catch (Exception e)
        {
            File.WriteAllText("final-light-error.txt",e.ToString());
            Debug.LogException(e);
            EditorApplication.Exit(1);
        }
    }
}
