// SPDX-License-Identifier: GPL-2.0-or-later
using System.Collections;
using System.IO;
using System.Reflection;
using NUnit.Framework;
using UnityEditor;
using UnityEngine;

namespace Blendity.LiveLink.Tests
{
    public partial class ReplayTests
    {
        static int PendingMeshes(LiveLinkApplier a) =>
            ((IDictionary)typeof(LiveLinkApplier).GetField("meshStale", BindingFlags.NonPublic | BindingFlags.Instance)
                .GetValue(a)).Count;

        [TestCase("Office Ceiling", 0, "Office Ceiling", "Office Ceiling", true)]
        [TestCase("Office Ceiling", 0, "Old ceiling", "Office Ceiling", false)]
        [TestCase("Office Ceiling", 0, "Office Ceiling", "Old ceiling", false)]
        [TestCase("New ceiling", 0, "Office Ceiling", "Office Ceiling", false)]
        [TestCase("Office Ceiling", 0, "office ceiling", "office ceiling", false)]
        [TestCase("Office Ceiling", 1, "Office Ceiling_LOD1", "Office Ceiling_LOD1", true)]
        [TestCase("Office Ceiling", 1, "Office Ceiling", "Office Ceiling", false)]
        [TestCase("Office Ceiling", 1, "Office Ceiling_LOD2", "Office Ceiling_LOD2", false)]
        [TestCase("Roof/West:1", 0, "Roof_West_1", "Roof_West_1", true)]
        [TestCase("Roof/West:1", 2, "Roof_West_1_LOD2", "Roof_West_1_LOD2", true)]
        [TestCase("CON", 0, "_CON", "_CON", true)]
        [TestCase("CON", 0, "CON", "CON", false)]
        [TestCase(null, 0, "Artist name", "Artist name", true)]
        public void MeshIdentitySkipsLabelPreflightOnlyForMatchingNames(
            string source, int level, string meshName, string fileStem, bool expected)
        {
            var matches = typeof(LiveLinkApplier).GetMethod("LabelMatches",
                BindingFlags.NonPublic | BindingFlags.Static);
            Assert.NotNull(matches);
            var go = new GameObject("Artist name");
            try
            {
                var link = go.AddComponent<BlendityLink>();
                link.LastSourceLabel = source;
                string path = "Assets/Meshes/Unique/" + fileStem + ".asset";
                Assert.AreEqual(expected, matches.Invoke(null, new object[] { link, level, meshName, path }));
            }
            finally { Object.DestroyImmediate(go); }
        }

        [Test]
        public void MeshIdentityLegacyLabelsAndLodOverridesSurviveSourceChanges()
        {
            var a = new LiveLinkApplier();
            MakeObject(a, 71, "Office Ceiling");
            ApplyMesh(a, 71);
            var go = a.Objects[71];
            var link = go.GetComponent<BlendityLink>();
            manualMeshPath = AssetDatabase.GetAssetPath(go.GetComponent<MeshFilter>().sharedMesh);
            Apply(a, "{\"t\":\"lod\",\"id\":71,\"screen\":[1,0.5]}");
            ApplyMesh(a, 71, 1);
            var level = go.GetComponent<LODGroup>().GetLODs()[1].renderers[0];
            var lod = level.GetComponent<MeshFilter>().sharedMesh;
            try
            {
                level.name = "Artist level";
                MakeObject(a, 71, "Ceiling");
                ApplyMesh(a, 71, 1);
                a.FlushMeshAssets();
                Assert.AreEqual("Ceiling", go.name);
                Assert.AreEqual("Artist level", level.name);
                Assert.AreEqual("Ceiling_LOD1", lod.name);
                Assert.AreEqual(link.MeshAssetGuid(1), MeshGuid(lod));
                StringAssert.EndsWith("/Ceiling_LOD1.asset", AssetDatabase.GetAssetPath(lod));
                go.name = "Artist rename";
                link.LastSourceLabel = link.LastWrittenLabel = null;
                MakeObject(a, 71, "Legacy source");
                a.FlushMeshAssets();
                Assert.AreEqual("Artist rename", go.name);
                Assert.AreEqual("Legacy source", go.GetComponent<MeshFilter>().sharedMesh.name);
                Assert.AreEqual("Legacy source_LOD1", lod.name);
                go.name = "Legacy source";
                MakeObject(a, 71, "Renamed again");
                a.FlushMeshAssets();
                Assert.AreEqual("Renamed again", go.name);
                link.SetMeshAssetGuid(2, link.MeshAssetGuid(0));
                MakeObject(a, 71, "Shared conflict");
                a.FlushMeshAssets();
                Assert.AreEqual("Renamed again", go.GetComponent<MeshFilter>().sharedMesh.name);
            }
            finally
            {
                manualMeshPath = AssetDatabase.GUIDToAssetPath(link.MeshAssetGuid(0));
                AssetDatabase.DeleteAsset(AssetDatabase.GetAssetPath(lod));
            }
        }

        [Test]
        public void MeshIdentityLateGeometryKeepsSourceLabelOnFirstImport()
        {
            var a = new LiveLinkApplier();
            MakeObject(a, 71, "Office Ceiling");
            a.FlushMeshAssets();
            ApplyMesh(a, 71);
            var mesh = a.Objects[71].GetComponent<MeshFilter>().sharedMesh;
            manualMeshPath = AssetDatabase.GetAssetPath(mesh);
            Assert.AreEqual("Office Ceiling", mesh.name);
            Assert.IsFalse(EditorUtility.IsDirty(mesh));
            ApplyMesh(a, 71);
            Assert.Zero(PendingMeshes(a));
        }

        [Test]
        public void MeshIdentityLabelsSurviveReloadAndRenameWithoutGeometry()
        {
            var a = new LiveLinkApplier();
            MakeObject(a, 71, "Office Ceiling");
            ApplyMesh(a, 71);
            a.FlushMeshAssets();
            var go = a.Objects[71];
            go.name = "Ceiling Upstairs";
            string guid = MeshGuid(go.GetComponent<MeshFilter>().sharedMesh);
            manualMeshPath = AssetDatabase.GUIDToAssetPath(guid);
            SaveAndReopen();
            a = new LiveLinkApplier();
            MakeObject(a, 71, "Office Ceiling");
            ApplyMesh(a, 71);
            Assert.Zero(PendingMeshes(a));
            go = a.Objects[71];
            Assert.AreEqual("Ceiling Upstairs", go.name);
            MakeObject(a, 71, "Upper Level");
            a.FlushMeshAssets();
            Assert.AreEqual("Ceiling Upstairs", go.name);
            var mesh = go.GetComponent<MeshFilter>().sharedMesh;
            Assert.AreEqual("Upper Level", mesh.name);
            Assert.AreEqual(guid, MeshGuid(mesh));
            manualMeshPath = AssetDatabase.GUIDToAssetPath(guid);
            StringAssert.EndsWith("/Upper Level.asset", manualMeshPath);
            var timestamp = File.GetLastWriteTimeUtc(manualMeshPath);
            Apply(a, "{\"t\":\"object\",\"id\":71,\"kind\":\"mesh\",\"name\":\"Upper Level\",\"position\":[4,2,0],\"materials\":[2,1]}");
            ApplyMesh(a, 71);
            Assert.Zero(PendingMeshes(a));
            a.FlushMeshAssets();
            Assert.AreEqual(timestamp, File.GetLastWriteTimeUtc(manualMeshPath));
        }

        [Test]
        public void MeshIdentityChecksUvNormalsTopologySkinAndShapes()
        {
            var a = new LiveLinkApplier();
            MakeObject(a, 71, "Office Ceiling");
            ApplyMesh(a, 71);
            var mesh = a.Objects[71].GetComponent<MeshFilter>().sharedMesh;
            manualMeshPath = AssetDatabase.GetAssetPath(mesh);
            var compare = typeof(LiveLinkApplier).GetMethod("SameStoredGeometry",
                BindingFlags.NonPublic | BindingFlags.Static);
            void Different(System.Action<Mesh> change)
            {
                var copy = Object.Instantiate(mesh);
                try
                {
                    Assert.IsTrue((bool)compare.Invoke(null, new object[] { mesh, copy }));
                    change(copy);
                    Assert.IsFalse((bool)compare.Invoke(null, new object[] { mesh, copy }));
                }
                finally { Object.DestroyImmediate(copy); }
            }
            Different(m => { var uv = m.uv; uv[0] += Vector2.right; m.uv = uv; });
            Different(m => { m.uv2 = m.uv; });
            Different(m => { var normals = m.normals; normals[0] = -normals[0]; m.normals = normals; });
            Different(m => { var tri = m.GetTriangles(0); System.Array.Reverse(tri); m.SetTriangles(tri, 0); });
            Different(m => { m.bindposes = new[] { Matrix4x4.identity }; });
            var weights = new BoneWeight[mesh.vertexCount];
            for (int i = 0; i < weights.Length; ++i) weights[i].weight0 = 1;
            mesh.boneWeights = weights;
            Different(m => { weights[0].boneIndex0 = 1; m.boneWeights = weights; });
            Different(m => { m.AddBlendShapeFrame("Shape", 100, m.vertices, null, null); });
            mesh.AddBlendShapeFrame("Shape", 100, mesh.vertices, null, null);
            Different(m => { m.ClearBlendShapes(); m.AddBlendShapeFrame("Shape", 100, m.normals, null, null); });
        }

        [Test]
        public void MeshIdentityReplayPreservesLocalLabelAndSkipsRedundantWrites()
        {
            var a = new LiveLinkApplier();
            MakeObject(a, 71, "Office Ceiling");
            ApplyMesh(a, 71);
            a.FlushMeshAssets();
            var go = a.Objects[71];
            var mesh = go.GetComponent<MeshFilter>().sharedMesh;
            string guid = MeshGuid(mesh);
            manualMeshPath = AssetDatabase.GetAssetPath(mesh);
            byte[] meta = File.ReadAllBytes(manualMeshPath + ".meta");
            int dirty = EditorUtility.GetDirtyCount(mesh);
            var then = File.GetLastWriteTimeUtc(manualMeshPath);
            ApplyMesh(a, 71);
            Debug.Log("Repeat mesh queued saves=" + PendingMeshes(a) + " dirty delta=" + (EditorUtility.GetDirtyCount(mesh) - dirty));
            Assert.Zero(PendingMeshes(a));
            a.FlushMeshAssets();
            Assert.AreEqual(dirty, EditorUtility.GetDirtyCount(mesh));
            Assert.AreEqual(then, File.GetLastWriteTimeUtc(manualMeshPath));

            go.name = "Ceiling Upstairs";
            MakeObject(a, 71, "Office Ceiling");
            ApplyMesh(a, 71);
            Assert.AreEqual("Ceiling Upstairs", go.name);
            Assert.AreEqual("Office Ceiling", mesh.name);
            Assert.Zero(PendingMeshes(a));
            mesh.name = "Generated legacy mismatch";
            ApplyMesh(a, 71);
            Assert.AreEqual("Office Ceiling", mesh.name);
            Assert.AreEqual(1, PendingMeshes(a));
            a.FlushMeshAssets();
            ApplyMesh(a, 71);
            Assert.Zero(PendingMeshes(a));
            Deform(a, 71, 2);
            Assert.AreEqual(1, PendingMeshes(a));
            a.FlushMeshAssets();
            Deform(a, 71, 2);
            Assert.Zero(PendingMeshes(a));
            Assert.AreEqual(guid, MeshGuid(mesh));
            Assert.AreSame(mesh, go.GetComponent<MeshFilter>().sharedMesh);
            CollectionAssert.AreEqual(meta, File.ReadAllBytes(manualMeshPath + ".meta"));
        }
    }
}
