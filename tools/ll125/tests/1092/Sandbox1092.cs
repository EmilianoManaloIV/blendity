// SPDX-License-Identifier: GPL-2.0-or-later
// In a fresh Unity 6 Windows scratch project copy both .cs files to Assets/Editor.
// Run -batchmode -quit -executeMethod Sandbox1092.Build -buildTarget Win64
using System.Collections.Generic;
using System.Linq;
using Blendity.LiveLink;
using UnityEditor;
using UnityEditor.Build.Reporting;
using UnityEditor.SceneManagement;
using UnityEngine;
using static Mesh1092;

public static class Sandbox1092
{
    static void Send(LiveLinkApplier app, string json, byte[] bytes = null)
    {
        var fields = (Dictionary<string, object>)MiniJson.Parse(json.Replace('\'', '"'));
        if (bytes != null) fields["bin"] = (double)bytes.Length;
        app.Apply(new LiveLinkMessage { Json = fields, Bin = bytes });
    }

    static string GuidOf(Mesh mesh)
    {
        Check(mesh && mesh.isReadable && mesh.subMeshCount == 2 && mesh.uv2.Length == 6 &&
            mesh.uv2[3] == new Vector2(.625f, .125f) && mesh.GetTriangles(1).SequenceEqual(new[] {3,5,4}), "native mesh");
        string guid = AssetDatabase.AssetPathToGUID(AssetDatabase.GetAssetPath(mesh));
        Check(!string.IsNullOrEmpty(guid), "mesh asset");
        return guid;
    }

    static string[] Inspect()
    {
        var a = GameObject.Find("Rack1");
        var b = GameObject.Find("Rack2");
        var skin = GameObject.Find("Rack3").GetComponent<SkinnedMeshRenderer>();
        Check(skin.bones.Length == 1 && skin.bones[0] && skin.sharedMesh.blendShapeCount == 1 &&
            skin.sharedMesh.boneWeights.Length == 6, "skinned renderer");
        Check(a.GetComponentInChildren<BoxCollider>() && !b.GetComponentInChildren<BoxCollider>(), "collision isolation");
        var materials = a.GetComponent<MeshRenderer>().sharedMaterials;
        Check(materials.Length == 2 && materials[0] && materials[1] && materials[0] != materials[1], "materials");
        var lod = a.GetComponent<LODGroup>().GetLODs()[1].renderers[0];
        var guids = new[] { GuidOf(a.GetComponent<MeshFilter>().sharedMesh), GuidOf(b.GetComponent<MeshFilter>().sharedMesh),
            GuidOf(lod.GetComponent<MeshFilter>().sharedMesh), GuidOf(skin.sharedMesh) };
        Check(guids.Distinct().Count() == 4, "owned slots");
        return guids;
    }

    public static void Build()
    {
        VerifyEditor();
        const string scenePath = "Assets/Check1092/Scene.unity";
        var report = BuildPipeline.BuildPlayer(new[] {scenePath}, "Build1092/Check.exe",
            BuildTarget.StandaloneWindows64, BuildOptions.None);
        Check(report.summary.result == BuildResult.Succeeded, "player build");
    }

    public static void VerifyEditor()
    {
        Check(Application.isBatchMode && !AssetDatabase.IsValidFolder("Assets/Check1092"), "Use a fresh batch project");
        Run();
        AssetDatabase.CreateFolder("Assets", "Check1092");
        const string scenePath = "Assets/Check1092/Scene.unity";
        var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
        var app = new LiveLinkApplier();
        var bytes = Fixture("", false);
        for (int i = 1; i <= 3; i++)
            Send(app, "{'t':'object','id':" + i + ",'kind':'mesh','name':'Rack" + i + "','materials':[1,2]}");
        const string first = "{'t':'mesh','id':1,'topology':42,'verts':4}";
        Send(app, first, bytes);
        Send(app, "{'t':'mesh','id':2,'topology':42,'verts':4}", bytes);
        Send(app, "{'t':'mesh','id':3,'skin':{'joints':[3]},'shapes':['Smile'],'topology':42,'verts':4}", Fixture());
        Send(app, "{'t':'lod','id':1,'screen':[0.5,0.25],'ratio':[1,0.5] }");
        Send(app, "{'t':'lodmesh','id':1,'level':1}", bytes);
        Send(app, "{'t':'collider','id':1,'shape':'box','center':[0,0,0],'size':[1,1,1]}");
        var rack = app.Objects[1];
        string original = GuidOf(rack.GetComponent<MeshFilter>().sharedMesh);
        try { Send(app, first, Fixture("partial", false)); }
        catch (System.FormatException) { }
        Check(original == GuidOf(rack.GetComponent<MeshFilter>().sharedMesh), "rejected update");
        Send(app, first, bytes);
        app.FlushMeshAssets();
        var materials = new Material[2];
        for (int i = 0; i < 2; i++)
        {
            materials[i] = new Material(Shader.Find("Standard")) { color = i == 0 ? Color.red : Color.blue };
            AssetDatabase.CreateAsset(materials[i], "Assets/Check1092/Slot" + i + ".mat");
        }
        foreach (var go in app.Objects.Values)
            foreach (var renderer in go.GetComponentsInChildren<Renderer>(true))
                renderer.sharedMaterials = materials;
        var expected = Inspect();
        Check(expected[0] == original, "stable GUID");
        Check(PrefabUtility.SaveAsPrefabAssetAndConnect(rack, "Assets/Check1092/Rack.prefab",
            InteractionMode.AutomatedAction), "save prefab");
        Check(EditorSceneManager.SaveScene(scene, scenePath), "save scene");
        EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
        EditorSceneManager.OpenScene(scenePath);
        Check(PrefabUtility.IsPartOfPrefabInstance(GameObject.Find("Rack1")) && expected.SequenceEqual(Inspect()), "reload");
        Debug.Log("1092 mesh, UV2, prefab and reload passed");
    }
}
