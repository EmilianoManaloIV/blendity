// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.IO;
using System.Linq;
using UnityEditor;
using UnityEngine;
using Blendity.LiveLink;

public static class JoinedProbe {
    static string root;
    static int index = 1;

    [Serializable]
    class Row {
        public string session, material, version;
        public float x, intensity, fov, strength;
        public int vertices;
        public string ambient;
        public float[] sky, equator, ground;
        public string[] groups, beforePersist;
        public long ms;
        public bool victim;
    }

    static float[] Linear(Color source) {
        Color c = source.linear;
        return new[] { c.r, c.g, c.b };
    }

    public static void Start() {
        root = Environment.GetEnvironmentVariable("LL_RUN");

        UnityReadback.Begin();
        if (!LiveLinkClient.Connect(int.Parse(Environment.GetEnvironmentVariable("LL_PORT"))))
            throw new Exception(LiveLinkClient.Status);
        EditorApplication.update += Tick;
    }

    static void Tick() {
        if (File.Exists(Path.Combine(root, "done"))) {
            EditorApplication.update -= Tick;
            LiveLinkClient.Disconnect();
            EditorApplication.Exit(0);
            return;
        }
        if (!File.Exists(Path.Combine(root, "read" + index))) return;
        var box = GameObject.Find("LL1130Box");
        var app = LiveLinkClient.Applier;
        if (!box || app == null || string.IsNullOrEmpty(app.Session)) return;
        var light = GameObject.Find("LL1130Light")?.GetComponentInChildren<Light>();
        var camera = GameObject.Find("LL1130Camera")?.GetComponentInChildren<Camera>();
        var mesh = box.GetComponent<MeshFilter>()?.sharedMesh;
        var material = box.GetComponent<Renderer>()?.sharedMaterial;
        string[] Groups() => Resources.FindObjectsOfTypeAll<BlendityVolumeGroup>()
            .Where(g => g && g.gameObject.scene.IsValid())
            .Select(g => g.GroupId + "=" + (g.Active ? "1" : "0")).OrderBy(id => id).ToArray();
        var preview = Groups();
        // Scratch scene only. Unity edit-mode previews intentionally leave triggers inert.
        app.PersistVolumeGroups();
        var row = new Row {
            session = app.Session, x = Mathf.Abs(box.transform.localPosition.x),
            victim = GameObject.Find("LL1130Delete") != null, version = Application.unityVersion,
            intensity = light ? light.intensity : -1, fov = camera ? camera.fieldOfView : -1,
            vertices = mesh ? mesh.vertexCount : 0, material = material ? material.name : "",
            ambient = RenderSettings.ambientMode.ToString(), strength = RenderSettings.ambientIntensity,
            sky = Linear(RenderSettings.ambientSkyColor),
            equator = Linear(RenderSettings.ambientEquatorColor),
            ground = Linear(RenderSettings.ambientGroundColor),
            groups = Groups(), beforePersist = preview,
            ms = DateTimeOffset.UtcNow.ToUnixTimeMilliseconds()
        };
        UnityReadback.Write(root, index, JsonUtility.ToJson(row), app);
        index++;
    }
}
