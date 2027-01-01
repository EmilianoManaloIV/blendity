// SPDX-License-Identifier: GPL-2.0-or-later
using NUnit.Framework;
using UnityEditor;
using UnityEngine;

namespace Blendity.LiveLink.Tests
{
    public partial class ReplayTests
    {
        [TestCase(false)]
        [TestCase(true)]
        public void OrdinaryRefreshRetainsOwnedBakeUntilUnbound(bool beforeRestore)
        {
            var applier = new LiveLinkApplier();
            var link = BakedReceiver(applier);
            var renderer = link.GetComponent<MeshRenderer>();
            var page = link.BakedPage;
            var mesh = link.BakedMesh;
            var chart = mesh.uv2;
            if (beforeRestore)
            {
                renderer.lightmapIndex = -1;
                LightmapSettings.lightmaps = System.Array.Empty<LightmapData>();
            }

            var reconnected = new LiveLinkApplier();
            ApplyMesh(reconnected, 1558);
            Assert.AreSame(page, link.BakedPage);
            Assert.AreSame(mesh, link.BakedMesh);
            Assert.AreSame(mesh, link.GetComponent<MeshFilter>().sharedMesh);
            CollectionAssert.AreEqual(chart, mesh.uv2);
            Assert.AreSame(page, LightmapSettings.lightmaps[renderer.lightmapIndex].lightmapColor);
            Apply(reconnected, "{\"t\":\"lightmapbind\",\"id\":1558,\"page\":\"\"}");
            ApplyMesh(reconnected, 1558);
            Assert.IsFalse(link.BakedPage);
            Assert.IsFalse(link.BakedMesh);
            Assert.IsEmpty(mesh.uv2);
        }

        [TestCase("geometry")]
        [TestCase("transform")]
        [TestCase("local-page")]
        public void OrdinaryRefreshRejectsStaleBakeAndRespectsLocalLighting(string change)
        {
            var applier = new LiveLinkApplier();
            var link = BakedReceiver(applier);
            var renderer = link.GetComponent<MeshRenderer>();
            if (change == "geometry")
            {
                var bytes = TwoSubmeshes();
                // The fixture ends in 72 bytes of positions and 12 bytes of indices.
                System.BitConverter.GetBytes(.25f).CopyTo(bytes, bytes.Length - 84);
                Apply(applier, "{\"t\":\"mesh\",\"id\":1558,\"verts\":6,\"bin\":" + bytes.Length + "}", bytes);
            }
            else
            {
                if (change == "transform") link.transform.position = Vector3.up;
                else LightmapSettings.lightmaps = new[] { new LightmapData { lightmapColor = Texture2D.whiteTexture } };
                ApplyMesh(applier, 1558);
            }
            Assert.IsFalse(link.BakedPage);
            Assert.IsFalse(link.BakedMesh);
            if (change == "local-page")
                Assert.AreSame(Texture2D.whiteTexture, LightmapSettings.lightmaps[renderer.lightmapIndex].lightmapColor);
            else
                Assert.That(renderer.lightmapIndex, Is.EqualTo(-1).Or.EqualTo(65535));
        }

        [TestCase(true, -1, 0, false)]
        [TestCase(false, -1, 0, true)]
        [TestCase(false, 0, 1, false)]
        public void OrdinaryRefreshRespectsNativeBakeBeforeSlotsLoad(bool nativeBake, int slot, int count, bool expected)
        {
            var gate = typeof(LiveLinkApplier).GetMethod("CanRestoreMissingSlot",
                System.Reflection.BindingFlags.NonPublic | System.Reflection.BindingFlags.Static);
            Assert.AreEqual(expected, gate.Invoke(null, new object[] { nativeBake, slot, count }));
        }

        [Test]
        public void OrdinaryRefreshExpandsSplitChartChannelsAndDeformsBothCopies()
        {
            var applier = new LiveLinkApplier();
            var link = BakedReceiver(applier, true);
            var mesh = link.BakedMesh;
            var chart = mesh.uv2;
            var page = link.BakedPage;
            var source = Quad(false);
            var reconnected = new LiveLinkApplier();
            Apply(reconnected, "{\"t\":\"mesh\",\"id\":1558,\"verts\":4,\"topology\":42,\"bin\":" +
                source.Length + "}", source);
            Assert.AreSame(page, link.BakedPage);
            CollectionAssert.AreEqual(chart, mesh.uv2);
            Assert.AreEqual(6, mesh.vertexCount);
            Assert.AreEqual(new Vector2(.25f, .75f), mesh.uv[0]);
            Assert.AreEqual(mesh.uv[0], mesh.uv[3]);
            Assert.AreEqual(mesh.uv[2], mesh.uv[4]);
            Assert.AreEqual(new Vector2(0, 0), mesh.uv[5]);

            var positions = new byte[48];
            System.Buffer.BlockCopy(new float[] { 0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 1, 0 }, 0, positions, 0, 48);
            Apply(reconnected, "{\"t\":\"deform\",\"id\":1558,\"verts\":4,\"topology\":42,\"bin\":48}", positions);
            Assert.AreEqual(1f, mesh.vertices[0].z);
            Assert.AreEqual(mesh.vertices[0], mesh.vertices[3]);
            Assert.AreEqual(mesh.normals[0], mesh.normals[3]);
            Assert.AreEqual(mesh.normals[2], mesh.normals[4]);
            Assert.IsFalse(link.BakedPage);
        }

        // Two triangles share the diagonal in the ordinary mesh. The chart
        // duplicates both endpoints and stores distinct UV2 for each island.
        static byte[] Quad(bool charted)
        {
            int vertices = charted ? 6 : 4;
            int stride = charted ? 28 : 20;
            int length = vertices * stride;
            string chart = charted ? @",{""bufferView"":0,""byteOffset"":20,""componentType"":5126,""count"":6,""type"":""VEC2""}" : "";
            string uv2 = charted ? @",""TEXCOORD_1"":3" : "";
            string json = @"{""asset"":{""version"":""2.0""},""buffers"":[{""byteLength"":" + (length + 12) + @"}],
                ""bufferViews"":[{""buffer"":0,""byteLength"":" + length + @",""byteStride"":" + stride + @"},
                    {""buffer"":0,""byteOffset"":" + length + @",""byteLength"":12}],
                ""accessors"":[{""bufferView"":0,""componentType"":5126,""count"":" + vertices + @",""type"":""VEC3""},
                    {""bufferView"":0,""byteOffset"":12,""componentType"":5126,""count"":" + vertices + @",""type"":""VEC2""},
                    {""bufferView"":1,""componentType"":5123,""count"":6,""type"":""SCALAR""}" + chart + @"],
                ""meshes"":[{""primitives"":[{""attributes"":{""POSITION"":0,""TEXCOORD_0"":1" + uv2 + @"},""indices"":2}]}]}";
            var header = System.Text.Encoding.UTF8.GetBytes(json.PadRight((json.Length + 3) & ~3));
            using (var stream = new System.IO.MemoryStream())
            using (var writer = new System.IO.BinaryWriter(stream))
            {
                writer.Write(0x46546C67u);
                writer.Write(2u);
                writer.Write(28 + header.Length + length + 12);
                writer.Write(header.Length);
                writer.Write(0x4E4F534Au);
                writer.Write(header);
                writer.Write(length + 12);
                writer.Write(0x004E4942u);
                var indices = new ushort[] { 0, 1, 2, 0, 2, 3 };
                for (int i = 0; i < vertices; ++i)
                {
                    int corner = charted ? indices[i] : i;
                    writer.Write(corner == 1 || corner == 2 ? 1f : 0f);
                    writer.Write(corner >= 2 ? 1f : 0f);
                    writer.Write(0f);
                    writer.Write(charted ? 0f : corner == 0 ? .25f : 0f);
                    writer.Write(charted ? 0f : corner == 0 ? .25f : 1f);
                    if (charted)
                    {
                        writer.Write(i / 6f);
                        writer.Write(i < 3 ? .25f : .75f);
                    }
                }
                for (int i = 0; i < indices.Length; ++i) writer.Write(charted ? (ushort)i : indices[i]);
                return stream.ToArray();
            }
        }

        BlendityLink BakedReceiver(LiveLinkApplier applier, bool split = false)
        {
            MakeObject(applier, 1558, "Tea Atrium");
            ApplyMesh(applier, 1558);
            var link = applier.Objects[1558].GetComponent<BlendityLink>();
            manualMeshPath = AssetDatabase.GetAssetPath(link.GetComponent<MeshFilter>().sharedMesh);
            Apply(applier, "{\"t\":\"lightmap\",\"page\":\"3\",\"width\":1,\"height\":1,\"bin\":12}", new byte[12]);
            Apply(applier, "{\"t\":\"lightmapbind\",\"id\":1558,\"page\":\"3\",\"binding\":\"7\"}");
            var chart = split ? Quad(true) : TwoSubmeshes(true);
            Apply(applier, "{\"t\":\"mesh\",\"id\":1558,\"verts\":6,\"lightmap\":\"3\",\"binding\":\"7\",\"bin\":" +
                chart.Length + "}", chart);
            Assert.IsTrue(link.BakedPage);
            Assert.AreEqual(6, link.BakedMesh.uv2.Length);
            return link;
        }
    }
}
