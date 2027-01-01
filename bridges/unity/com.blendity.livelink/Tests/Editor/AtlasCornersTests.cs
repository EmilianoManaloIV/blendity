// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text;
using NUnit.Framework;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Blendity.LiveLink.Tests
{
    public partial class ReplayTests
    {
        static byte[] JoinedQuad()
        {
            const string doc = @"{""asset"":{""version"":""2.0""},""buffers"":[{""byteLength"":60}],
                ""bufferViews"":[{""buffer"":0,""byteLength"":48},{""buffer"":0,""byteOffset"":48,""byteLength"":12}],
                ""accessors"":[{""bufferView"":0,""componentType"":5126,""count"":4,""type"":""VEC3""},
                             {""bufferView"":1,""componentType"":5123,""count"":6,""type"":""SCALAR""}],
                ""meshes"":[{""primitives"":[{""attributes"":{""POSITION"":0},""indices"":1}]}]}";
            var json = Encoding.UTF8.GetBytes(doc.PadRight((doc.Length + 3) & ~3));
            using var stream = new MemoryStream();
            using var writer = new BinaryWriter(stream);
            writer.Write(0x46546C67u);
            writer.Write(2u); writer.Write(28 + json.Length + 60);
            writer.Write(json.Length); writer.Write(0x4E4F534Au); writer.Write(json);
            writer.Write(60); writer.Write(0x004E4942u);
            foreach (float n in new float[] { 0,0,0, -1,0,0, -1,1,0, 0,1,0 }) writer.Write(n);
            foreach (ushort i in new ushort[] { 0,2,1, 0,3,2 }) writer.Write(i);
            return stream.ToArray();
        }

        // Four shared corners with non-uniform UV0. The incident faces have
        // different material gradients, so re-deriving tangents after a split
        // would also change the shading along the original shared edge.
        static byte[] TexturedJoinedQuad()
        {
            const string doc = @"{""asset"":{""version"":""2.0""},""buffers"":[{""byteLength"":140}],
                ""bufferViews"":[{""buffer"":0,""byteLength"":128,""byteStride"":32},
                    {""buffer"":0,""byteOffset"":128,""byteLength"":12}],
                ""accessors"":[{""bufferView"":0,""componentType"":5126,""count"":4,""type"":""VEC3""},
                    {""bufferView"":0,""byteOffset"":12,""componentType"":5126,""count"":4,""type"":""VEC3""},
                    {""bufferView"":0,""byteOffset"":24,""componentType"":5126,""count"":4,""type"":""VEC2""},
                    {""bufferView"":1,""componentType"":5123,""count"":6,""type"":""SCALAR""}],
                ""meshes"":[{""primitives"":[{""attributes"":{""POSITION"":0,""NORMAL"":1,""TEXCOORD_0"":2},""indices"":3}]}]}";
            var json = Encoding.UTF8.GetBytes(doc.PadRight((doc.Length + 3) & ~3));
            using var stream = new MemoryStream();
            using var writer = new BinaryWriter(stream);
            writer.Write(0x46546C67u);
            writer.Write(2u); writer.Write(28 + json.Length + 140);
            writer.Write(json.Length); writer.Write(0x4E4F534Au); writer.Write(json);
            writer.Write(140); writer.Write(0x004E4942u);
            foreach (float n in new float[] {
                0,0,0, 0,0,1, 0,1,
                -1,0,0, 0,0,1, 1,1,
                -1,1,0, 0,0,1, 1,.25f,
                0,1,0, 0,0,1, .25f,0 }) writer.Write(n);
            foreach (ushort i in new ushort[] { 0,2,1, 0,3,2 }) writer.Write(i);
            return stream.ToArray();
        }

        static void SplitPacket(LiveLinkApplier a, int revision, bool stale)
        {
            using var stream = new MemoryStream();
            using var writer = new BinaryWriter(stream);
            writer.Write(Encoding.ASCII.GetBytes("BAP1"));
            writer.Write(1); writer.Write(1); writer.Write(0); writer.Write(new byte[32]);
            writer.Write((float)revision); writer.Write(0f); writer.Write(0f);
            var page = stream.ToArray();
            ulong hash = 14695981039346656037UL;
            foreach (byte b in page) hash = unchecked((hash ^ b) * 1099511628211UL);
            writer.Write(Encoding.ASCII.GetBytes("BAB1"));
            writer.Write(hash); writer.Write(2UL);
            var methods = BindingFlags.Static | BindingFlags.NonPublic;
            var type = typeof(LiveLinkApplier);
            writer.Write((ulong)type.GetMethod("Placement", methods).Invoke(null, new object[] { Matrix4x4.identity }));
            writer.Write(3UL);
            foreach (float f in new float[] { 8,1,1,0,0 }) writer.Write(f);
            var binding = stream.ToArray().Skip(60).ToArray();
            var points = new[] { Vector3.zero, Vector3.right, new Vector3(1,1,0), Vector3.up };
            int corner = 0;
            foreach (int i in new[] { 0,1,2, 0,2,3 })
            {
                var v = points[i];
                writer.Write(i); writer.Write(corner);
                writer.Write(stale && corner == 5 ? 9f : v.x); writer.Write(v.y); writer.Write(v.z);
                writer.Write(.05f + v.x * .4f + (corner >= 3 ? .5f : 0f));
                writer.Write(.05f + v.y * .4f);
                ++corner;
            }
            var bytes = stream.ToArray();
            var content = (string)type.GetMethod("BakeContent", methods).Invoke(null, new object[] {
                new Dictionary<ulong,byte[]> { [hash] = page },
                new Dictionary<ulong,byte[]> { [42] = binding },
                new Dictionary<ulong,byte[]> { [42] = bytes.Skip(116).ToArray() },
                Array.Empty<ulong>(), Array.Empty<long>() });
            string body = "{'pages':[{'id':'" + hash + "','size':60}],'bindings':[{'owner':'42','size':56}]," +
                "'corners':[{'owner':'42','size':168}],'clears':[],'directLights':[],'bake127':'" + content + "'}";
            Bulk(a, "atlas", revision, body, bytes);
        }

        [TestCase(false, false)]
        [TestCase(true, false)]
        [TestCase(true, true)]
        public void PairedAtlasSplitsOnlyUV2SeamsAndAcceptsAnotherSave(bool textured, bool localTangents)
        {
            scenePath = AssetDatabase.GenerateUniqueAssetPath("Assets/BlendityChartSplit.unity");
            Assert.IsTrue(EditorSceneManager.SaveScene(testScene, scenePath));
            const string pair = "p/b/room";
            var type = typeof(LiveLinkApplier);
            var method = BindingFlags.Instance | BindingFlags.NonPublic;
            string key = (string)type.GetMethod("SceneKey", BindingFlags.Static | BindingFlags.NonPublic).Invoke(null, null);
            string journal = key + "." + Hash128.Compute(pair) + ".";
            var a = new LiveLinkApplier();
            string guid = null;
            try
            {
                EditorPrefs.SetString(key, pair);
                type.GetMethod("Hello", method).Invoke(a, null);
                string peer = "'peer':'" + a.Peer + "','session':'s','scene':'room'";
                void Send(string text) => Apply(a, text.Replace((char)39, '"'));
                Send("{'t':'ll125','v':1,'ready':true," + peer + "}");
                Send("{'t':'sync126','project':'p','branch':'b','mode':'protect'," + peer + "}");
                Send("{'t':'sync','objects':1}");
                Send("{'t':'object','id':42,'kind':'mesh','name':'Split Quad','static':true}");
                Send("{'t':'sync_end'}");
                var bytes = textured ? TexturedJoinedQuad() : JoinedQuad();
                void MeshFrame() => Apply(a, ("{'t':'mesh','id':42,'topology':42,'verts':4,'bin':" + bytes.Length +
                    ",'meshSource':'mesh_42','instanceMode':'follow'}").Replace((char)39, '"'), bytes);
                MeshFrame();
                var go = a.Objects[42];
                var mesh = go.GetComponent<MeshFilter>().sharedMesh;
                manualMeshPath = AssetDatabase.GetAssetPath(mesh);
                guid = MeshGuid(mesh);
                var points = mesh.triangles.Select(i => mesh.vertices[i]).ToArray();
                SplitPacket(a, 1, true);
                StringAssert.Contains("Stale corner", Diagnostic(a));
                Assert.AreEqual(4, mesh.vertexCount);
                Assert.IsEmpty(mesh.uv2);
                var frame = mesh.tangents;
                Assert.AreEqual(textured ? 4 : 0, frame.Length);
                if (localTangents)
                {
                    frame[0].w *= -1;
                    mesh.tangents = frame;
                    SplitPacket(a, 2, false);
                    StringAssert.Contains("Keeping edited mesh tangents", Diagnostic(a));
                    Assert.AreEqual(4, mesh.vertexCount);
                    Assert.IsEmpty(mesh.uv2);
                    Assert.IsFalse(go.GetComponent<BlendityLink>().BakedPage);
                    CollectionAssert.AreEqual(frame, mesh.tangents);
                    return;
                }
                var corners = textured ? mesh.triangles.Select(i => frame[i]).ToArray() : frame;
                SplitPacket(a, 2, false);
                Assert.IsEmpty(Diagnostic(a));
                Assert.AreEqual(6, mesh.vertexCount);
                Assert.AreEqual(6, mesh.uv2.Length);
                Assert.AreNotEqual(mesh.uv2[mesh.triangles[0]], mesh.uv2[mesh.triangles[3]]);
                Assert.AreEqual(6, mesh.normals.Length);
                Assert.AreEqual(6, mesh.uv.Length);
                CollectionAssert.AreEqual(points, mesh.triangles.Select(i => mesh.vertices[i]).ToArray());
                if (textured) CollectionAssert.AreEqual(corners, mesh.triangles.Select(i => mesh.tangents[i]).ToArray());
                MeshFrame();
                SplitPacket(a, 3, false);
                Assert.IsEmpty(Diagnostic(a));
                Assert.AreEqual(6, mesh.vertexCount);
                Assert.AreSame(mesh, go.GetComponent<MeshFilter>().sharedMesh);
                Assert.AreEqual(guid, MeshGuid(mesh));
                Assert.AreEqual(3, go.GetComponent<BlendityLink>().BakedPage.GetPixel(0,0).r);
                if (textured) CollectionAssert.AreEqual(corners, mesh.triangles.Select(i => mesh.tangents[i]).ToArray());
            }
            finally
            {
                type.GetMethod("CloseReceiver", method).Invoke(a, null);
                foreach (string k in new[]{key, journal + "42.created", journal + "nativeMeshes", journal + "mesh." + guid})
                    EditorPrefs.DeleteKey(k);
            }
        }
    }
}
