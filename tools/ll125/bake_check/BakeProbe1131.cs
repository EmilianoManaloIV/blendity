// SPDX-License-Identifier: GPL-2.0-or-later
// With AtlasSmoke1095.cs in a new disposable batch project only.
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using Blendity.LiveLink;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.Rendering;
using UnityEngine.SceneManagement;

public static class BakeProbe1131
{
    public static void Run()
    {
        const string path = "Assets/BakeProbe1131.asset";
        if (!Application.isBatchMode || File.Exists(path) || Lightmapping.isRunning ||
            !File.Exists("Probe1131.scratch"))
            throw new InvalidOperationException("Use a fresh marked batch project");
        var pipeline = GraphicsSettings.currentRenderPipeline;
        var id = pipeline ? pipeline.GetType().Name : "";
        var profile = id == "" ? "Built-in" : id == "UniversalRenderPipelineAsset" ? "URP" :
            id == "HDRenderPipelineAsset" ? "HDRP" : throw new Exception(id);
        var original = SceneManager.GetActiveScene();
        var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Additive);
        try
        {
            if (SceneManager.GetActiveScene() != scene) SceneManager.SetActiveScene(scene);
            if (SceneManager.GetActiveScene() != scene) throw new Exception("Cannot activate probe");
            var go = new GameObject("Probe",
                typeof(MeshRenderer), typeof(MeshFilter), typeof(BlendityLink));
            if (go.scene != scene) UnityEngine.SceneManagement.SceneManager.MoveGameObjectToScene(go, scene);
            go.GetComponent<BlendityLink>().Kind = "mesh";
            var mesh = new Mesh();
            mesh.vertices = new[] { Vector3.zero, Vector3.right, Vector3.up };
            mesh.triangles = new[] { 0, 1, 2 };
            mesh.uv2 = new[] { Vector2.zero, Vector2.right, Vector2.up };
            AssetDatabase.CreateAsset(mesh, path);
            go.GetComponent<MeshFilter>().sharedMesh = mesh;
            var method = typeof(NativeBake).GetMethod("Eligible", BindingFlags.NonPublic | BindingFlags.Static);
            int Count() => ((IEnumerable<MeshRenderer>)method.Invoke(null, new object[] { scene })).Count();
            if (Count() != 0) throw new Exception("non-static target accepted");
            GameObjectUtility.SetStaticEditorFlags(go, StaticEditorFlags.ContributeGI);
            if (Count() != 1) throw new Exception("static target excluded");
        }
        finally
        {
            SceneManager.SetActiveScene(original);
            EditorSceneManager.CloseScene(scene, true);
        }
        var color = NativeBake.ImportIssue(id, false, false, false);
        if (color == null)
        {
            AtlasSmoke1095.Run();
            color = "legacy-import";
        }
        Debug.Log(string.Join("|", "BAKE1131", "Unity/" + profile, "eligible", "excluded", color,
            "not-tested", NativeBake.ImportIssue(id, false, true, false),
            NativeBake.ImportIssue(id, false, false, true)));
    }
}
