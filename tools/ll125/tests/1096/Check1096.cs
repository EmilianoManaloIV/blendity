// SPDX-License-Identifier: GPL-2.0-or-later
// In a scratch Unity project, copy to Assets/Editor. Run with -executeMethod Check1096.Run.
// Use a fresh empty active scene and a graphics device for each pipeline.
using System;
using System.IO;
using System.Reflection;
using Blendity.LiveLink;
using UnityEngine;
using UnityEngine.Rendering;
using Object = UnityEngine.Object;

public static class Check1096
{
    static void Require(bool ok, string detail)
    {
        if (!ok) throw new InvalidOperationException(detail);
    }

    public static void Run()
    {
        var go = new GameObject("1096 fixture");
        var look = go.AddComponent<BlendityLook>();
        var camera = go.AddComponent<Camera>();
        camera.enabled = false;
        camera.cullingMask = 0;
        camera.backgroundColor = Color.gray;
        camera.clearFlags = CameraClearFlags.SolidColor;
        var previous = RenderTexture.active;
        float reflection = RenderSettings.reflectionIntensity;
        var dir = Directory.CreateDirectory(Path.Combine(Application.temporaryCachePath, Guid.NewGuid().ToString()));
        var path = Path.Combine(dir.FullName, "gray.png");
        try
        {
            Require(RenderProfiles.Profile != "Unavailable", "Select a supported pipeline");
            look.RememberSceneLighting();
            RenderSettings.reflectionIntensity = reflection > 0.5f ? 0 : 1;
            var apply = typeof(RenderProfiles).GetMethod("Apply", BindingFlags.NonPublic | BindingFlags.Static);
            object[] args = { look, 0f, "Standard", null, null, null, null };
            apply.Invoke(null, args);
            if (RenderProfiles.Profile != "UnityBuiltin")
            {
                Require(look.OwnsVolume() && look.LinkedVolume.enabled, look.ProfileStatus);
                Require(!look.ProfileStatus.Contains("Skipped"), look.ProfileStatus);
                var native = new GameObject("1096 native");
                try
                {
                    var type = look.LinkedVolume.GetType();
                    var second = (Behaviour)native.AddComponent(type);
                    var field = type.GetField("sharedProfile");
                    var old = look.LinkedProfile;
                    field.SetValue(second, old);
                    apply.Invoke(null, args);
                    Require(old && old != look.LinkedProfile && (Object)field.GetValue(second) == old, "Shared profile lost");
                    look.RestoreSceneLighting();
                    Require(second.enabled && !look.LinkedVolume.enabled, "Wrong volume disabled");
                    field.SetValue(look.LinkedVolume, old);
                    look.LinkedVolume.enabled = true;
                    look.RestoreSceneLighting();
                    Require(look.LinkedVolume.enabled, "Local replacement disabled");
                }
                finally { Object.DestroyImmediate(native); }
            }
            look.RestoreSceneLighting();
            Require(RenderSettings.reflectionIntensity == reflection && look.PreserveLocalLook, "Restore failed");
            RenderProfiles.Capture(camera, path, 1920, 1080);
            Require(File.Exists(path + ".json") && new FileInfo(path).Length > 0, "Missing evidence");
            Require(!camera.targetTexture && RenderTexture.active == previous, "Target lost");
            camera.clearFlags = CameraClearFlags.Depth;
            try
            {
                RenderProfiles.Capture(camera, path + ".bad.png", 16, 16);
                throw new Exception("Accepted undefined background");
            }
            catch (InvalidOperationException) { }
            Debug.Log("1096 " + RenderProfiles.Profile + " smoke passed. Inspect " + path);
        }
        finally
        {
            RenderSettings.reflectionIntensity = reflection;
            Object.DestroyImmediate(go);
        }
    }
}
