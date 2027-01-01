// SPDX-License-Identifier: GPL-2.0-or-later
using System.IO;
using System.Text;
using NUnit.Framework;
using UnityEditor;
using UnityEngine;
using UnityEngine.Rendering;

namespace Blendity.LiveLink.Tests
{
    public partial class ReplayTests
    {
        // GLB uses a mirrored X axis and flipped V. The Unity face has normal -Z,
        // increasing U along +X and increasing V along +Y.
        static byte[] TangentTriangle(string surface)
        {
            string attributes = surface == "missing normals" ? "" : @",""NORMAL"":1";
            if (surface != "missing UV") attributes += @",""TEXCOORD_0"":2";
            string json = @"{""asset"":{""version"":""2.0""},""buffers"":[{""byteLength"":104}],
                ""bufferViews"":[{""buffer"":0,""byteLength"":96,""byteStride"":32},
                    {""buffer"":0,""byteOffset"":96,""byteLength"":6}],
                ""accessors"":[{""bufferView"":0,""componentType"":5126,""count"":3,""type"":""VEC3""},
                    {""bufferView"":0,""byteOffset"":12,""componentType"":5126,""count"":3,""type"":""VEC3""},
                    {""bufferView"":0,""byteOffset"":24,""componentType"":5126,""count"":3,""type"":""VEC2""},
                    {""bufferView"":1,""componentType"":5123,""count"":3,""type"":""SCALAR""}],
                ""meshes"":[{""primitives"":[{""attributes"":{""POSITION"":0" + attributes + @"},""indices"":3}]}]}";
            var header = Encoding.UTF8.GetBytes(json.PadRight((json.Length + 3) & ~3));
            using (var stream = new MemoryStream())
            using (var writer = new BinaryWriter(stream))
            {
                writer.Write(0x46546C67u);
                writer.Write(2u);
                writer.Write(28 + header.Length + 104);
                writer.Write(header.Length);
                writer.Write(0x4E4F534Au);
                writer.Write(header);
                writer.Write(104);
                writer.Write(0x004E4942u);
                float u = surface == "mirrored" ? -1 : surface == "flat UV" ? 0 : 1;
                float y = surface == "flat geometry" ? 0 : 1;
                foreach (float part in new float[] {
                    0, 0, 0, 0, 0, -1, 0, 1,
                    -1, 0, 0, 0, 0, -1, u, 1,
                    0, y, 0, 0, 0, -1, 0, 0 })
                    writer.Write(part);
                foreach (ushort index in new ushort[] { 0, 1, 2, 0 }) writer.Write(index);
                return stream.ToArray();
            }
        }

        static void ReplayTangentTriangle(LiveLinkApplier applier, string surface = "regular")
        {
            var bytes = TangentTriangle(surface);
            Apply(applier, "{\"t\":\"mesh\",\"id\":1576,\"verts\":3,\"topology\":42,\"bin\":" +
                bytes.Length + "}", bytes);
        }

        Mesh FirstTangentMesh(LiveLinkApplier applier, string surface = "regular")
        {
            MakeObject(applier, 1576, "Arcade plaster");
            ReplayTangentTriangle(applier, surface);
            var mesh = applier.Objects[1576].GetComponent<MeshFilter>().sharedMesh;
            manualMeshPath = AssetDatabase.GetAssetPath(mesh);
            return mesh;
        }

        static void AssertMaterialFrame(Mesh mesh, int direction)
        {
            Assert.AreEqual(4, mesh.GetVertexAttributeDimension(VertexAttribute.Tangent));
            Assert.AreEqual(mesh.vertexCount, mesh.tangents.Length);
            foreach (var t in mesh.tangents)
            {
                Assert.That(t.x, Is.EqualTo(direction).Within(.0001f));
                Assert.That(t.y, Is.EqualTo(0).Within(.0001f));
                Assert.That(t.z, Is.EqualTo(0).Within(.0001f));
                Assert.AreEqual(-direction, t.w);
            }
        }

        [TestCase(false)]
        [TestCase(true)]
        public void MissingTangentsRepairOnceAndKeepMeshIdentityAndNativeChart(bool charted)
        {
            var applier = new LiveLinkApplier();
            var mesh = FirstTangentMesh(applier);
            AssertMaterialFrame(mesh, 1);
            var guid = MeshGuid(mesh);
            var normals = mesh.normals;
            var uv = mesh.uv;
            var renderer = applier.Objects[1576].GetComponent<MeshRenderer>();
            if (charted)
            {
                mesh.uv2 = new[] { Vector2.one, Vector2.up, Vector2.right };
                LightmapSettings.lightmaps = new[] { new LightmapData { lightmapColor = Texture2D.whiteTexture } };
                renderer.lightmapIndex = 0;
            }
            var chart = mesh.uv2;
            mesh.tangents = System.Array.Empty<Vector4>();
            EditorUtility.SetDirty(mesh);
            AssetDatabase.SaveAssetIfDirty(mesh);
            Assert.IsFalse(mesh.HasVertexAttribute(VertexAttribute.Tangent));

            ReplayTangentTriangle(applier);
            Assert.AreSame(mesh, renderer.GetComponent<MeshFilter>().sharedMesh);
            Assert.AreEqual(guid, MeshGuid(mesh));
            AssertMaterialFrame(mesh, 1);
            CollectionAssert.AreEqual(normals, mesh.normals);
            CollectionAssert.AreEqual(uv, mesh.uv);
            CollectionAssert.AreEqual(chart, mesh.uv2);
            if (charted) Assert.AreSame(Texture2D.whiteTexture, LightmapSettings.lightmaps[renderer.lightmapIndex].lightmapColor);
            applier.FlushMeshAssets();
            var lastWrite = File.GetLastWriteTimeUtc(manualMeshPath);
            ReplayTangentTriangle(applier);
            Assert.Zero(PendingMeshes(applier));
            applier.FlushMeshAssets();
            Assert.AreEqual(lastWrite, File.GetLastWriteTimeUtc(manualMeshPath));
            ReplayTangentTriangle(applier, "mirrored");
            AssertMaterialFrame(mesh, -1);
            CollectionAssert.AreEqual(chart, mesh.uv2);
        }

        [Test]
        public void DeformationRotatesTheMaterialFrameAlongWithTheSurface()
        {
            var applier = new LiveLinkApplier();
            var mesh = FirstTangentMesh(applier);
            AssertMaterialFrame(mesh, 1);
            var positions = new byte[36];
            System.Buffer.BlockCopy(new float[] { 0, 0, 0, 0, 0, 1, 0, 1, 0 }, 0, positions, 0, 36);
            Apply(applier, "{\"t\":\"deform\",\"id\":1576,\"verts\":3,\"topology\":42,\"bin\":36}", positions);
            Assert.AreEqual(Vector3.forward, mesh.vertices[1]);
            foreach (var t in mesh.tangents)
            {
                Assert.That(t.z, Is.EqualTo(1).Within(.0001f));
                Assert.AreEqual(-1f, t.w);
            }
        }

        [TestCase("missing normals")]
        [TestCase("missing UV")]
        [TestCase("flat UV")]
        [TestCase("flat geometry")]
        public void UndefinedMaterialFramesDoNotLeaveStaleTangents(string surface)
        {
            var applier = new LiveLinkApplier();
            var mesh = FirstTangentMesh(applier);
            AssertMaterialFrame(mesh, 1);
            ReplayTangentTriangle(applier, surface);
            Assert.IsFalse(mesh.HasVertexAttribute(VertexAttribute.Tangent));
            Assert.IsEmpty(mesh.tangents);
            applier.FlushMeshAssets();
            ReplayTangentTriangle(applier, surface);
            Assert.Zero(PendingMeshes(applier));
        }
    }
}
