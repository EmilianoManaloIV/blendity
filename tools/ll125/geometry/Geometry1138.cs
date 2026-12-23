// Copy into Assets/Editor of the isolated project only.
using System;
using System.IO;
using System.Linq;
using System.Collections.Generic;
using UnityEngine;
using UnityEditor;

public static class Geometry1138
{
    [Serializable] class Paint
    {
        public float metallic = -1, roughness = -1, occlusion = -1, opacity = -1;
    }

    [Serializable] class Sample
    {
        public string mesh, path;
        public string[] materials;
        public float[] world, tip, weights;
        public List<int> slots = new List<int>();
        public List<float> p = new List<float>(), n = new List<float>(), t = new List<float>();
        public List<float> uv0 = new List<float>(), uv2 = new List<float>();
        public int level = -1;
        public float localRoughness = -1;
        public Paint paint = new Paint();
    }

    static Texture2D Map(Material m, params string[] names)
    {
        foreach (string key in names)
            if (m.HasProperty(key) && m.GetTexture(key) is Texture2D tex) return tex;
        return null;
    }

    static float Rough(Material m)
    {
        var mask = Map(m, "_MaskMap", "_MetallicGlossMap");
        if (mask) return mask.isReadable ? 1 - mask.GetPixel(0, 0).a : -1;
        foreach (string key in new[]{"_Smoothness", "_Glossiness"})
            if (m.HasProperty(key)) return 1 - m.GetFloat(key);
        return -1;
    }

    static Sample Read(Renderer renderer)
    {
        var skin = renderer as SkinnedMeshRenderer;
        var mesh = skin ? skin.sharedMesh : renderer.GetComponent<MeshFilter>().sharedMesh;
        var mats = renderer.sharedMaterials;
        var s = new Sample {
            mesh = mesh.GetInstanceID().ToString(), path = renderer.gameObject.scene.path + "/" + renderer.name,
            materials = mats.Select(m => m ? m.name : "").ToArray(),
            world = Enumerable.Range(0, 12).Select(i => renderer.localToWorldMatrix[i/4,i%4]).ToArray()
        };
        if (renderer.name == "b" && mats.Length >= 2 && mats[0] && mats[1])
        {
            s.localRoughness = Rough(mats[1]);
            var m = mats[0];
            s.paint.roughness = Rough(m);
            var mask = Map(m, "_MaskMap", "_MetallicGlossMap");
            if (mask && mask.isReadable) s.paint.metallic = mask.GetPixel(0,0).r;
            var ao = Map(m, "_MaskMap", "_OcclusionMap");
            if (ao && ao.isReadable) s.paint.occlusion = ao.GetPixel(0,0).g;
            var color = Map(m, "_BaseColorMap", "_BaseMap", "_MainTex");
            if (color && color.isReadable) s.paint.opacity = color.GetPixel(0,0).a;
        }
        var pos = mesh.vertices;
        var normals = mesh.normals;
        var tangents = mesh.tangents;
        var uv = mesh.uv;
        var chart = mesh.uv2;
        for (int slot = 0; slot < mesh.subMeshCount; slot++)
        {
            var indices = mesh.GetTriangles(slot);
            for (int j = 0; j < indices.Length; j++)
            {
                int i = indices[j];
                if (j % 3 == 0) s.slots.Add(slot);
                for (int k = 0; k < 3; k++) s.p.Add(pos[i][k]);
                if (normals.Length > i) for (int k = 0; k < 3; k++) s.n.Add(normals[i][k]);
                if (tangents.Length > i) for (int k = 0; k < 4; k++) s.t.Add(tangents[i][k]);
                if (uv.Length > i) s.uv0.AddRange(new[]{uv[i].x, uv[i].y});
                if (chart.Length > i) s.uv2.AddRange(new[]{chart[i].x, chart[i].y});
            }
        }
        if (mesh.name == "LOD0" || mesh.name == "LOD1") s.level = mesh.name[3] - '0';
        if (skin)
        {
            var baked = new Mesh();
            try {
                skin.BakeMesh(baked);
                s.p = baked.vertices.SelectMany(v => new[]{v.x,v.y,v.z}).ToList();
            } finally { UnityEngine.Object.DestroyImmediate(baked); }
            var bones = skin.bones;
            int root = Array.FindIndex(bones, b => b && b.name == "root");
            int tip = Array.FindIndex(bones, b => b && b.name == "tip");
            if (root >= 0 && tip >= 0)
            {
                var delta = skin.worldToLocalMatrix * bones[tip].localToWorldMatrix * mesh.bindposes[tip];
                s.tip = new[]{delta.m03,delta.m13,delta.m23};
                s.weights = mesh.boneWeights.SelectMany(w => new[]{root,tip}.Select(i =>
                    (w.boneIndex0 == i ? w.weight0 : 0) + (w.boneIndex1 == i ? w.weight1 : 0) +
                    (w.boneIndex2 == i ? w.weight2 : 0) + (w.boneIndex3 == i ? w.weight3 : 0))).ToArray();
            }
        }
        return s;
    }

    [MenuItem("Tools/Geometry 1138")]
    public static void Capture() => Write(Environment.GetEnvironmentVariable("LL1138_OUT"));

    public static void Write(string path)
    {
        var all = Resources.FindObjectsOfTypeAll<Renderer>().Where(r => r.gameObject.scene.isLoaded).ToArray();
        var fields = new List<string>{"\"engine\":\"Unity\""};
        foreach (string key in new[]{"a","b","modifier","lod","skin"})
        {
            var r = all.SingleOrDefault(x => x.name == key);
            if (r) fields.Add("\"" + key + "\":" + JsonUtility.ToJson(Read(r)));
        }
        using (var stream = new FileStream(path, FileMode.CreateNew))
        using (var writer = new StreamWriter(stream)) writer.Write("{" + string.Join(",",fields) + "}");
    }
}
