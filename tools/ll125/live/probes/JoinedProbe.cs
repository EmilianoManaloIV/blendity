// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.IO;
using UnityEditor;
using UnityEngine;
using Blendity.LiveLink;

public static class JoinedProbe {
    static string root;
    static int index = 1;

    [Serializable]
    class Row {
        public string session, material, version;
        public float x, intensity, fov;
        public int vertices;
        public long ms;
        public bool victim;
    }

    public static void Start() {
        root = Environment.GetEnvironmentVariable("LL_RUN");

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
        var row = new Row {
            session = app.Session, x = Mathf.Abs(box.transform.localPosition.x),
            victim = GameObject.Find("LL1130Delete") != null, version = Application.unityVersion,
            intensity = light ? light.intensity : -1, fov = camera ? camera.fieldOfView : -1,
            vertices = mesh ? mesh.vertexCount : 0, material = material ? material.name : "",
            ms = DateTimeOffset.UtcNow.ToUnixTimeMilliseconds()
        };
        File.WriteAllText(Path.Combine(root, "unity" + index + ".json"), JsonUtility.ToJson(row));
        index++;
    }
}
