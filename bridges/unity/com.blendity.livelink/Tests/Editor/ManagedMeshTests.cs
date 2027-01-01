// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.Collections.Generic;
using System.IO;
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
        // Both owners share the colour page but receive different UV2 rectangles.
        // Moving the rectangles on a later revision forces another mesh preflight.
        static void SendPairedAtlas(LiveLinkApplier a, int revision)
        {
            using var stream = new MemoryStream();
            using var writer = new BinaryWriter(stream);
            writer.Write(Encoding.ASCII.GetBytes("BAP1"));
            writer.Write(1); writer.Write(1); writer.Write(0); writer.Write(new byte[32]);
            writer.Write((float)revision); writer.Write(0f); writer.Write(0f);
            var page = stream.ToArray();
            ulong hash = 14695981039346656037UL;
            foreach (byte b in page) hash = unchecked((hash ^ b) * 1099511628211UL);
            var type = typeof(LiveLinkApplier);
            var flags = BindingFlags.Static | BindingFlags.NonPublic;
            var placement = (ulong)type.GetMethod("Placement", flags).Invoke(null, new object[] { Matrix4x4.identity });
            var bindings = new Dictionary<ulong, byte[]>();
            var corners = new Dictionary<ulong, byte[]>();
            foreach (ulong id in new ulong[] { 42, 43 })
            {
                stream.SetLength(0);
                writer.Write(Encoding.ASCII.GetBytes("BAB1"));
                writer.Write(hash); writer.Write(2UL); writer.Write(placement); writer.Write(3UL);
                writer.Write(8f); writer.Write(.5f); writer.Write(1f);
                writer.Write(id == 42 ? 0f : .5f); writer.Write(0f);
                bindings.Add(id, stream.ToArray());
                stream.SetLength(0);
                var points = new[] { Vector3.zero, Vector3.right, new Vector3(1, 1, 0), Vector3.up };
                foreach (int index in new[] { 0, 1, 2, 0, 2, 3 })
                {
                    var point = points[index];
                    writer.Write(index); writer.Write(index);
                    writer.Write(point.x); writer.Write(point.y); writer.Write(point.z);
                    writer.Write(.1f * revision + point.x * .4f); writer.Write(.1f + point.y * .4f);
                }
                corners.Add(id, stream.ToArray());
            }
            var content = (string)type.GetMethod("BakeContent", flags).Invoke(null, new object[] {
                new Dictionary<ulong, byte[]> { [hash] = page }, bindings, corners,
                Array.Empty<ulong>(), Array.Empty<long>() });
            string body = "{'pages':[{'id':'" + hash + "','size':60}]," +
                "'bindings':[{'owner':'42','size':56},{'owner':'43','size':56}]," +
                "'corners':[{'owner':'42','size':168},{'owner':'43','size':168}]," +
                "'clears':[],'directLights':[],'bake127':'" + content + "'}";
            stream.SetLength(0);
            writer.Write(page);
            writer.Write(bindings[42]); writer.Write(bindings[43]);
            writer.Write(corners[42]); writer.Write(corners[43]);
            Bulk(a, "atlas", revision, body, stream.ToArray());
        }

        [TestCase(false)]
        [TestCase(true)]
        public void OrdinaryMeshRechecksSavedReferencesBeforeUpdatingInPlace(bool otherScene)
        {
            scenePath = AssetDatabase.GenerateUniqueAssetPath("Assets/BlendityOrdinaryMesh.unity");
            Assert.IsTrue(EditorSceneManager.SaveScene(testScene, scenePath));
            var type = typeof(LiveLinkApplier);
            var flags = BindingFlags.Instance | BindingFlags.NonPublic;
            string key = (string)type.GetMethod("SceneKey", BindingFlags.Static | BindingFlags.NonPublic).Invoke(null, null);
            const string pair = "p/b/s";
            string journal = key + "." + Hash128.Compute(pair) + ".";
            string external = AssetDatabase.GenerateUniqueAssetPath("Assets/BlendityMeshReference" +
                (otherScene ? ".unity" : ".prefab"));
            var a = new LiveLinkApplier();
            void Send(string text, byte[] bytes = null) => Apply(a, text.Replace((char)39, '"'), bytes);
            void Deliver(byte[] bytes) => Send("{'t':'mesh','id':42,'meshSource':'mesh_42','instanceMode':'follow','bin':" +
                bytes.Length + "}", bytes);
            try
            {
                EditorPrefs.SetString(key, pair);
                type.GetMethod("Hello", flags).Invoke(a, null);
                string peer = "'peer':'" + a.Peer + "','session':'xx','scene':'s'";
                Send("{'t':'ll125','v':1,'ready':true," + peer + "}");
                Send("{'t':'sync126','project':'p','branch':'b','mode':'protect'," + peer + "}");
                Send("{'t':'sync','objects':1}");
                MakeObject(a, 42, "Wall");
                Send("{'t':'sync_end'}");
                var initial = TwoSubmeshes();
                var changed = TwoSubmeshes();
                BitConverter.GetBytes(2f).CopyTo(changed, changed.Length - 84 + 12);
                Deliver(initial);
                a.FlushMeshAssets();
                var go = a.Objects[42];
                var filter = go.GetComponent<MeshFilter>();
                var mesh = filter.sharedMesh;
                string guid = MeshGuid(mesh);
                string path = AssetDatabase.GetAssetPath(mesh);
                Assert.AreEqual(-1f, mesh.vertices[1].x);
                Assert.IsTrue(EditorSceneManager.SaveScene(testScene));
                // The saved owning scene is allowed to reference its own mesh.
                Deliver(initial);
                a.FlushMeshAssets();
                var before = File.ReadAllBytes(path);
                var copy = new GameObject("Artist reference", typeof(MeshFilter));
                try
                {
                    copy.GetComponent<MeshFilter>().sharedMesh = mesh;
                    if (otherScene)
                    {
                        var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Additive);
                        try
                        {
                            UnityEngine.SceneManagement.SceneManager.MoveGameObjectToScene(copy, scene);
                            Assert.IsTrue(EditorSceneManager.SaveScene(scene, external));
                        }
                        finally
                        {
                            UnityEngine.SceneManagement.SceneManager.SetActiveScene(testScene);
                            EditorSceneManager.CloseScene(scene, true);
                        }
                    }
                    else Assert.IsTrue(PrefabUtility.SaveAsPrefabAsset(copy, external));
                }
                finally { if (copy) UnityEngine.Object.DestroyImmediate(copy); }
                CollectionAssert.Contains(AssetDatabase.GetDependencies(external, false), path);
                Assert.IsFalse(EditorUtility.IsDirty(mesh));
                int dirtyCount = EditorUtility.GetDirtyCount(mesh);
                if (otherScene)
                {
                    // A closed scene cannot be affected by a proven read-only replay.
                    // A subsequent write still needs a fresh dependency scan.
                    Deliver(initial);
                }
                else
                {
                    // A loaded prefab is a live foreign filter, even on an identical replay.
                    var prefab = AssetDatabase.LoadAssetAtPath<GameObject>(external);
                    Assert.AreSame(mesh, prefab.GetComponent<MeshFilter>().sharedMesh);
                    Assert.Throws<InvalidOperationException>(() => Deliver(initial));
                }
                a.FlushMeshAssets();
                Assert.AreSame(mesh, filter.sharedMesh);
                Assert.AreEqual(guid, MeshGuid(mesh));
                Assert.AreEqual(path, AssetDatabase.GetAssetPath(mesh));
                Assert.IsFalse(EditorUtility.IsDirty(mesh));
                Assert.AreEqual(dirtyCount, EditorUtility.GetDirtyCount(mesh));
                CollectionAssert.AreEqual(before, File.ReadAllBytes(path));
                Assert.Throws<InvalidOperationException>(() => Deliver(changed));
                Assert.AreSame(mesh, filter.sharedMesh);
                Assert.AreEqual(-1f, mesh.vertices[1].x);
                CollectionAssert.AreEqual(before, File.ReadAllBytes(path));

                Assert.IsTrue(AssetDatabase.DeleteAsset(external));
                Deliver(changed);
                a.FlushMeshAssets();
                Assert.AreSame(go, a.Objects[42]);
                Assert.AreSame(mesh, filter.sharedMesh);
                Assert.AreEqual(guid, MeshGuid(mesh));
                Assert.AreEqual(-2f, mesh.vertices[1].x);
                CollectionAssert.AreNotEqual(before, File.ReadAllBytes(path));

                // An unsaved artist edit must still prevent replay, even when the
                // incoming geometry matches the last saved version.
                var edited = mesh.vertices;
                edited[1].x = -3f;
                mesh.vertices = edited;
                EditorUtility.SetDirty(mesh);
                Assert.Throws<InvalidOperationException>(() => Deliver(changed));
                Assert.AreSame(mesh, filter.sharedMesh);
                Assert.AreEqual(-3f, mesh.vertices[1].x);
                Assert.IsTrue(EditorUtility.IsDirty(mesh));
            }
            finally
            {
                type.GetMethod("CloseReceiver", flags).Invoke(a, null);
                if (AssetDatabase.LoadMainAssetAtPath(external)) AssetDatabase.DeleteAsset(external);
                foreach (string guid in EditorPrefs.GetString(journal + "nativeMeshes", "").Split(','))
                {
                    string path = AssetDatabase.GUIDToAssetPath(guid);
                    if (path.StartsWith(MeshFolder, StringComparison.Ordinal)) AssetDatabase.DeleteAsset(path);
                    EditorPrefs.DeleteKey(journal + "mesh." + guid);
                }
                foreach (string suffix in new[] { "nativeMeshes", "42.created", "42.mesh", "42.max" })
                    EditorPrefs.DeleteKey(journal + suffix);
                EditorPrefs.DeleteKey(key);
            }
        }

        [Test]
        public void PairedAtlasRechecksPrefabDependenciesBeforeWritingEitherMesh()
        {
            scenePath = AssetDatabase.GenerateUniqueAssetPath("Assets/BlendityAtlasOwners.unity");
            Assert.IsTrue(EditorSceneManager.SaveScene(testScene, scenePath));
            var type = typeof(LiveLinkApplier);
            var flags = BindingFlags.Instance | BindingFlags.NonPublic;
            string key = (string)type.GetMethod("SceneKey", BindingFlags.Static | BindingFlags.NonPublic).Invoke(null, null);
            const string pair = "p/b/room";
            string journal = key + "." + Hash128.Compute(pair) + ".";
            string prefab = AssetDatabase.GenerateUniqueAssetPath("Assets/BlendityAtlasReference.prefab");
            var a = new LiveLinkApplier();
            try
            {
                EditorPrefs.SetString(key, pair);
                type.GetMethod("Hello", flags).Invoke(a, null);
                string peer = "'peer':'" + a.Peer + "','session':'s','scene':'room'";
                void Send(string text, byte[] bytes = null) => Apply(a, text.Replace((char)39, '"'), bytes);
                Send("{'t':'ll125','v':1,'ready':true," + peer + "}");
                Send("{'t':'sync126','project':'p','branch':'b','mode':'protect'," + peer + "}");
                Send("{'t':'sync','objects':2}");
                foreach (int id in new[] { 42, 43 })
                    Send("{'t':'object','id':" + id + ",'kind':'mesh','name':'Wall " + id + "','static':true}");
                Send("{'t':'sync_end'}");
                var bytes = JoinedQuad();
                foreach (int id in new[] { 42, 43 })
                    Send("{'t':'mesh','id':" + id + ",'topology':42,'verts':4,'bin':" + bytes.Length +
                        ",'meshSource':'mesh_" + id + "','instanceMode':'follow'}", bytes);
                a.FlushMeshAssets();
                var first = a.Objects[42].GetComponent<MeshFilter>().sharedMesh;
                var second = a.Objects[43].GetComponent<MeshFilter>().sharedMesh;
                Assert.AreNotEqual(MeshGuid(first), MeshGuid(second));
                Assert.IsTrue(EditorSceneManager.SaveScene(testScene));
                SendPairedAtlas(a, 1);
                Assert.IsEmpty(Diagnostic(a));
                var before = first.uv2;
                var other = second.uv2;
                Assert.AreEqual(4, before.Length);
                Assert.AreEqual(4, other.Length);
                Assert.AreNotEqual(before[0], other[0]);
                var page = a.Objects[42].GetComponent<BlendityLink>().BakedPage;
                Assert.IsTrue(page);
                Assert.AreSame(page, a.Objects[43].GetComponent<BlendityLink>().BakedPage);

                // Only the saved prefab refers to the second mesh outside the scene.
                var copy = new GameObject("Artist copy", typeof(MeshFilter));
                try
                {
                    copy.GetComponent<MeshFilter>().sharedMesh = second;
                    Assert.IsTrue(PrefabUtility.SaveAsPrefabAsset(copy, prefab));
                }
                finally { UnityEngine.Object.DestroyImmediate(copy); }
                CollectionAssert.Contains(AssetDatabase.GetDependencies(prefab, false), AssetDatabase.GetAssetPath(second));
                SendPairedAtlas(a, 2);
                StringAssert.Contains("Keeping an edited or unverified Unity mesh", Diagnostic(a));
                CollectionAssert.AreEqual(before, first.uv2);
                CollectionAssert.AreEqual(other, second.uv2);
                Assert.AreSame(page, a.Objects[42].GetComponent<BlendityLink>().BakedPage);
                Assert.AreSame(page, a.Objects[43].GetComponent<BlendityLink>().BakedPage);

                Assert.IsTrue(AssetDatabase.DeleteAsset(prefab));
                SendPairedAtlas(a, 3);
                Assert.IsEmpty(Diagnostic(a));
                Assert.AreNotEqual(before[0], first.uv2[0]);
                Assert.AreNotEqual(other[0], second.uv2[0]);
                Assert.AreEqual(3, a.Objects[42].GetComponent<BlendityLink>().BakedPage.GetPixel(0, 0).r);
            }
            finally
            {
                type.GetMethod("CloseReceiver", flags).Invoke(a, null);
                if (AssetDatabase.LoadMainAssetAtPath(prefab)) AssetDatabase.DeleteAsset(prefab);
                foreach (string guid in EditorPrefs.GetString(journal + "nativeMeshes", "").Split(','))
                {
                    string path = AssetDatabase.GUIDToAssetPath(guid);
                    if (path.StartsWith(MeshFolder, StringComparison.Ordinal)) AssetDatabase.DeleteAsset(path);
                    EditorPrefs.DeleteKey(journal + "mesh." + guid);
                }
                foreach (string suffix in new[] { "nativeMeshes", "42.created", "43.created" })
                    EditorPrefs.DeleteKey(journal + suffix);
                EditorPrefs.DeleteKey(key);
            }
        }

        [Test]
        public void PairedChartReusesClosedSceneReferenceButRefusesWrites()
        {
            scenePath = AssetDatabase.GenerateUniqueAssetPath("Assets/BlendityChartOwners.unity");
            Assert.IsTrue(EditorSceneManager.SaveScene(testScene, scenePath));
            var type = typeof(LiveLinkApplier);
            var flags = BindingFlags.Instance | BindingFlags.NonPublic;
            string key = (string)type.GetMethod("SceneKey", BindingFlags.Static | BindingFlags.NonPublic).Invoke(null, null);
            const string pair = "p/b/room";
            string journal = key + "." + Hash128.Compute(pair) + ".";
            string external = AssetDatabase.GenerateUniqueAssetPath("Assets/BlendityChartReference.unity");
            var a = new LiveLinkApplier();
            try
            {
                EditorPrefs.SetString(key, pair);
                type.GetMethod("Hello", flags).Invoke(a, null);
                string peer = "'peer':'" + a.Peer + "','session':'s','scene':'room'";
                void Send(string text, byte[] bytes = null) => Apply(a, text.Replace((char)39, '"'), bytes);
                Send("{'t':'ll125','v':1,'ready':true," + peer + "}");
                Send("{'t':'sync126','project':'p','branch':'b','mode':'protect'," + peer + "}");
                Send("{'t':'sync','objects':2}");
                foreach (int id in new[] { 42, 43 })
                    Send("{'t':'object','id':" + id + ",'kind':'mesh','name':'Wall " + id + "','static':true}");
                Send("{'t':'sync_end'}");
                var bytes = TexturedJoinedQuad();
                foreach (int id in new[] { 42, 43 })
                    Send("{'t':'mesh','id':" + id + ",'topology':42,'verts':4,'bin':" + bytes.Length +
                        ",'meshSource':'mesh_" + id + "','instanceMode':'follow'}", bytes);
                a.FlushMeshAssets();
                var first = a.Objects[42].GetComponent<MeshFilter>().sharedMesh;
                var second = a.Objects[43].GetComponent<MeshFilter>().sharedMesh;
                Assert.AreNotEqual(MeshGuid(first), MeshGuid(second));
                Assert.IsTrue(EditorSceneManager.SaveScene(testScene));
                SendPairedAtlas(a, 1);
                Assert.IsEmpty(Diagnostic(a));
                var before = first.uv2;
                var other = second.uv2;
                Assert.AreEqual(4, before.Length);
                Assert.AreEqual(4, other.Length);
                Assert.AreNotEqual(before[0], other[0]);
                var page = a.Objects[42].GetComponent<BlendityLink>().BakedPage;
                Assert.IsTrue(page);
                Assert.AreSame(page, a.Objects[43].GetComponent<BlendityLink>().BakedPage);

                var go = a.Objects[42];
                var filter = go.GetComponent<MeshFilter>();
                var renderer = go.GetComponent<MeshRenderer>();
                string path = AssetDatabase.GetAssetPath(first);
                string guid = MeshGuid(first);
                var tangents = first.tangents;
                Assert.AreEqual(first.vertexCount, tangents.Length);
                Assert.IsTrue(EditorSceneManager.SaveScene(testScene));
                var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Additive);
                try
                {
                    var copy = new GameObject("Artist reference", typeof(MeshFilter));
                    UnityEngine.SceneManagement.SceneManager.MoveGameObjectToScene(copy, scene);
                    copy.GetComponent<MeshFilter>().sharedMesh = first;
                    Assert.IsTrue(EditorSceneManager.SaveScene(scene, external));
                }
                finally
                {
                    UnityEngine.SceneManagement.SceneManager.SetActiveScene(testScene);
                    EditorSceneManager.CloseScene(scene, true);
                }
                CollectionAssert.Contains(AssetDatabase.GetDependencies(external, false), path);
                var stored = File.ReadAllBytes(path);
                Assert.IsFalse(EditorUtility.IsDirty(first));
                int dirty = EditorUtility.GetDirtyCount(first);
                void Deliver(byte[] data) => Send("{'t':'mesh','id':42,'topology':42,'verts':4,'bin':" +
                    data.Length + ",'meshSource':'mesh_42','instanceMode':'follow'}", data);
                Deliver(bytes);
                a.FlushMeshAssets();
                // The final 140 bytes contain four interleaved position, normal
                // and UV0 records followed by twelve bytes of indices.
                foreach (int offset in new[] { 0, 12, 24 })
                {
                    var changed = (byte[])bytes.Clone();
                    BitConverter.GetBytes(.25f).CopyTo(changed, changed.Length - 140 + offset);
                    Assert.Throws<InvalidOperationException>(() => Deliver(changed));
                }
                Assert.AreSame(first, filter.sharedMesh);
                Assert.AreEqual(guid, MeshGuid(first));
                Assert.AreEqual(path, AssetDatabase.GetAssetPath(first));
                Assert.IsFalse(EditorUtility.IsDirty(first));
                Assert.AreEqual(dirty, EditorUtility.GetDirtyCount(first));
                CollectionAssert.AreEqual(stored, File.ReadAllBytes(path));
                CollectionAssert.AreEqual(before, first.uv2);
                CollectionAssert.AreEqual(tangents, first.tangents);
                Assert.AreSame(page, go.GetComponent<BlendityLink>().BakedPage);
                Assert.AreSame(page, LightmapSettings.lightmaps[renderer.lightmapIndex].lightmapColor);
                var edited = first.normals;
                edited[0] = Vector3.up;
                first.normals = edited;
                EditorUtility.SetDirty(first);
                Assert.Throws<InvalidOperationException>(() => Deliver(bytes));
                Assert.AreEqual(Vector3.up, first.normals[0]);
            }
            finally
            {
                type.GetMethod("CloseReceiver", flags).Invoke(a, null);
                if (AssetDatabase.LoadMainAssetAtPath(external)) AssetDatabase.DeleteAsset(external);
                foreach (string guid in EditorPrefs.GetString(journal + "nativeMeshes", "").Split(','))
                {
                    string path = AssetDatabase.GUIDToAssetPath(guid);
                    if (path.StartsWith(MeshFolder, StringComparison.Ordinal)) AssetDatabase.DeleteAsset(path);
                    EditorPrefs.DeleteKey(journal + "mesh." + guid);
                }
                foreach (string suffix in new[] { "nativeMeshes", "42.created", "43.created" })
                    EditorPrefs.DeleteKey(journal + suffix);
                EditorPrefs.DeleteKey(key);
            }
        }

        [UnityEngine.TestTools.UnityTest]
        public System.Collections.IEnumerator PairingChangedDuringSyncPausesForReview()
        {
            scenePath = AssetDatabase.GenerateUniqueAssetPath("Assets/BlendityPairReview.unity");
            Assert.IsTrue(EditorSceneManager.SaveScene(testScene, scenePath));
            string key = (string)typeof(LiveLinkApplier).GetMethod("SceneKey",
                BindingFlags.Static | BindingFlags.NonPublic).Invoke(null, null);
            string scene = Guid.NewGuid().ToString("N");
            string pair = "p/b/" + scene;
            string owner = "Blendity.PairOwner." + Hash128.Compute(pair);
            bool held = LiveLinkClient.Held;
            var server = new System.Net.Sockets.TcpListener(System.Net.IPAddress.Loopback, 0);
            server.Start();
            try
            {
                EditorPrefs.SetString(key, pair);
                Assert.IsTrue(LiveLinkClient.Connect(((System.Net.IPEndPoint)server.LocalEndpoint).Port));
                double deadline = EditorApplication.timeSinceStartup + 10;
                while ((!server.Pending() || !LiveLinkClient.Connected) && EditorApplication.timeSinceStartup < deadline)
                    yield return null;
                Assert.IsTrue(server.Pending() && LiveLinkClient.Connected, LiveLinkClient.Status);
                using (var socket = server.AcceptTcpClient())
                {
                    var a = LiveLinkClient.Applier;
                    string peer = "'peer':'" + a.Peer + "','session':'xx','scene':'" + scene + "'";
                    void Send(string text) => Apply(a, text.Replace('\'', '"'));
                    Send("{'t':'ll125','v':1,'ready':true," + peer + "}");
                    Send("{'t':'sync126','project':'p','branch':'b','mode':'protect'," + peer + "}");
                    Send("{'t':'sync','objects':0}");
                    Send("{'t':'sync_end'}");
                    EditorPrefs.SetString(owner, "another scene");
                    while (LiveLinkClient.Connected && EditorApplication.timeSinceStartup < deadline)
                        yield return null;
                    Assert.IsTrue(LiveLinkClient.Held);
                    Assert.IsFalse(LiveLinkClient.Busy);
                    StringAssert.Contains("Another Unity scene owns this pairing", LiveLinkClient.Status);
                    Assert.AreEqual("another scene", EditorPrefs.GetString(owner));
                    Assert.AreEqual(pair, EditorPrefs.GetString(key));
                }
            }
            finally
            {
                LiveLinkClient.Disconnect();
                LiveLinkClient.Held = held;
                EditorPrefs.DeleteKey(owner);
                EditorPrefs.DeleteKey(key);
                server.Stop();
            }
        }

        public static void ProbeBlockoutSave()
        {
            var replay = new ReplayTests();
            replay.OpenScratchScene();
            try { replay.BlockoutSaveUpdatesRenderedWall(); }
            finally { replay.CloseScratchScene(); }
        }

        [Test]
        public void BlockoutSaveUpdatesRenderedWall()
        {
            if (SystemInfo.graphicsDeviceType == UnityEngine.Rendering.GraphicsDeviceType.Null ||
                UnityEngine.Rendering.GraphicsSettings.currentRenderPipeline)
                Assert.Ignore("Requires a graphics device and the built-in render pipeline.");
            scenePath = AssetDatabase.GenerateUniqueAssetPath("Assets/BlendityWallReplay.unity");
            Assert.IsTrue(EditorSceneManager.SaveScene(testScene, scenePath));
            var type = typeof(LiveLinkApplier);
            var flags = BindingFlags.Instance | BindingFlags.NonPublic;
            string key = (string)type.GetMethod("SceneKey", BindingFlags.Static | BindingFlags.NonPublic).Invoke(null, null);
            string pair = "p/b/" + Guid.NewGuid().ToString("N");
            string journal = key + "." + Hash128.Compute(pair) + ".";
            var a = new LiveLinkApplier();
            var camera = new GameObject("Wall camera").AddComponent<Camera>();
            camera.enabled = false;
            camera.cullingMask = 1 << 30;
            camera.orthographic = true;
            camera.orthographicSize = 2;
            camera.transform.position = new Vector3(-2, .5f, -5);
            camera.clearFlags = CameraClearFlags.SolidColor;
            camera.backgroundColor = Color.black;
            var target = new RenderTexture(128, 128, 24);
            camera.targetTexture = target;
            var material = new Material(Shader.Find("Unlit/Color")) { color = Color.white };
            var pixels = new Texture2D(128, 128);
            var prior = RenderTexture.active;
            var failures = new System.Collections.Generic.List<string>();
            try
            {
                EditorPrefs.SetString(key, pair);
                type.GetMethod("Hello", flags).Invoke(a, null);
                string peer = "'peer':'" + a.Peer + "','session':'xx'";
                string scene = pair.Split('/')[2];
                void Send(string text) => Apply(a, text.Replace('\'', '"'));
                Send("{'t':'ll125','v':1,'ready':true,'scene':'" + scene + "'," + peer + "}");
                Send("{'t':'sync126','project':'p','branch':'b','scene':'" + scene + "','mode':'protect'," + peer + "}");
                Send("{'t':'sync','objects':1}");
                MakeObject(a, 42, "Wall");
                Send("{'t':'sync_end'}");
                var go = a.Objects[42];
                go.layer = 30;
                var filter = go.GetComponent<MeshFilter>();
                var renderer = go.GetComponent<MeshRenderer>();
                Mesh original = null;
                string guid = null;
                for (int revision = 1; revision <= 3; ++revision)
                {
                    var bytes = TwoSubmeshes();
                    int start = bytes.Length - 84;
                    float width = revision == 1 ? 1 : 2;
                    BitConverter.GetBytes(width).CopyTo(bytes, start + 12);
                    // Face the camera, then reverse the second face without moving its vertices.
                    bytes[start + 74] = 2;
                    bytes[start + 76] = 1;
                    if (revision != 3) { bytes[start + 80] = 2; bytes[start + 82] = 1; }
                    string header = "{'t':'mesh','id':42,'bin':" + bytes.Length +
                        ",'meshSource':'mesh_42','instanceMode':'follow'," + peer +
                        ",'revision126':{'type':'revision126','project':'p','branch':'b','scene':'" + scene +
                        "','object':'42','component':'mesh','asset':'','op':'final','revision':'" + revision + "'}}";
                    var stream = new LiveLinkStream();
                    var line = Encoding.UTF8.GetBytes(header.Replace('\'', '"') + "\n");
                    stream.Feed(line, line.Length);
                    stream.Feed(bytes, bytes.Length);
                    type.GetMethod("ApplyIncoming", flags).Invoke(a, new object[] { stream.Next() });
                    a.FlushMeshAssets();
                    if (revision == 1)
                    {
                        original = filter.sharedMesh;
                        Assert.IsTrue(original);
                        guid = MeshGuid(original);
                    }
                    var mesh = filter.sharedMesh;
                    var slots = renderer.sharedMaterials;
                    renderer.sharedMaterials = new[] { material, material };
                    try { camera.Render(); }
                    finally { renderer.sharedMaterials = slots; }
                    RenderTexture.active = target;
                    pixels.ReadPixels(new Rect(0, 0, 128, 128), 0, 0);
                    RenderTexture.active = prior;
                    bool extended = pixels.GetPixel(80, 54).r > .5f;
                    bool second = pixels.GetPixel(54, 54).r > .5f;
                    bool first = pixels.GetPixel(118, 54).r > .5f;
                    var triangles = mesh.GetTriangles(1);
                    int lit = Array.FindAll(pixels.GetPixels32(), c => c.r > 128).Length;
                    string result = $"WALL revision={revision} path={AssetDatabase.GetAssetPath(mesh)} guid={MeshGuid(mesh)} " +
                        $"lit={lit} enabled={renderer.enabled} active={go.activeInHierarchy} layer={go.layer} bounds={renderer.bounds} " +
                        $"object={go.GetInstanceID()} mesh={mesh.GetInstanceID()} uv2={mesh.uv2.Length} " +
                        $"vertex={mesh.vertices[1]} indices={string.Join(",", triangles)} first={first} extended={extended} second={second} " +
                        $"journal={EditorPrefs.GetString(journal + "42.mesh")}";
                    Debug.Log(result);
                    if (mesh != original || MeshGuid(mesh) != guid || go != a.Objects[42] ||
                        mesh.vertices[1].x != -width || triangles[1] != (revision == 3 ? 5 : 4) ||
                        !first || extended != (revision != 1) || second != (revision != 3))
                        failures.Add(result);
                }
                Assert.IsEmpty(failures, string.Join("\n", failures));
            }
            finally
            {
                RenderTexture.active = prior;
                camera.targetTexture = null;
                UnityEngine.Object.DestroyImmediate(target);
                UnityEngine.Object.DestroyImmediate(pixels);
                UnityEngine.Object.DestroyImmediate(material);
                foreach (string id in EditorPrefs.GetString(journal + "nativeMeshes", "").Split(','))
                {
                    var path = AssetDatabase.GUIDToAssetPath(id);
                    if (path.StartsWith(MeshFolder, StringComparison.Ordinal)) AssetDatabase.DeleteAsset(path);
                    EditorPrefs.DeleteKey(journal + "mesh." + id);
                }
                foreach (string suffix in new[] { "nativeMeshes", "42.created", "42.mesh", "42.max" })
                    EditorPrefs.DeleteKey(journal + suffix);
                EditorPrefs.DeleteKey(key);
            }
        }

        [TestCase(0), TestCase(1), TestCase(2), TestCase(3), TestCase(4), TestCase(5), TestCase(6), TestCase(7), TestCase(8)]
        [TestCase(9), TestCase(10), TestCase(11), TestCase(12), TestCase(13), TestCase(14)]
        public void MeshIdentityRecoversInPlace(int damage)
        {
            scenePath = AssetDatabase.GenerateUniqueAssetPath("Assets/BlendityManagedReplay.unity");
            Assert.IsTrue(EditorSceneManager.SaveScene(testScene, scenePath));
            var type = typeof(LiveLinkApplier);
            var key = (string)type.GetMethod("SceneKey", BindingFlags.Static | BindingFlags.NonPublic).Invoke(null, null);
            Assert.IsNotEmpty(key);
            const string pair = "p/b/s";
            string journal = key + "." + Hash128.Compute(pair) + ".";
            var a = new LiveLinkApplier();
            void Send(string text, byte[] bytes = null) => Apply(a, text.Replace('\'', '"'), bytes);
            void Deliver(int id, byte[] bytes, string mode = "follow", string source = "mesh_42", bool lod = false)
            {
                string header = lod ? "'t':'lodmesh','level':1" : "'t':'mesh'";
                Send("{" + header + ",'id':" + id + ",'meshSource':'" + source + "','instanceMode':'" +
                    mode + "','bin':" + bytes.Length + "}", bytes);
            }
            try
            {
                EditorPrefs.SetString(key, pair);
                var hello = (byte[])type.GetMethod("Hello", BindingFlags.Instance | BindingFlags.NonPublic).Invoke(a, null);
                StringAssert.Contains("managed127=1", Encoding.UTF8.GetString(hello));
                Assert.LessOrEqual(hello.Length, 512);
                string peer = "'peer':'" + a.Peer + "','session':'xx'";
                Send("{'t':'ll125','v':1,'ready':true,'scene':'s'," + peer + "}");
                Send("{'t':'sync126','project':'p','branch':'b','scene':'s','mode':'protect'," + peer + "}");
                Send("{'t':'sync','objects':2}");
                MakeObject(a, 42, "Wall");
                MakeObject(a, 43, "Second wall");
                Send("{'t':'sync_end'}");
                var plain = TwoSubmeshes();

                Deliver(42, plain);
                Deliver(43, plain);
                var go = a.Objects[42];
                var filter = go.GetComponent<MeshFilter>();
                var follower = a.Objects[43].GetComponent<MeshFilter>();
                string guid = MeshGuid(filter.sharedMesh);
                string path = AssetDatabase.GetAssetPath(filter.sharedMesh);
                TestContext.WriteLine($"owner=42 object={go.GetInstanceID()} renderer={filter.GetInstanceID()} level=0 guid={guid} path={path}");
                Send("{'t':'collider','id':42,'shape':'mesh'}");
                var collider = go.GetComponentInChildren<MeshCollider>();
                Assert.IsTrue(collider);
                if (damage >= 9)
                {
                    // The scene still references its saved mesh when a later catalog write
                    // records a second asset for the same slot. Both assets survive.
                    a.FlushMeshAssets();
                    Assert.IsTrue(EditorSceneManager.SaveScene(testScene, scenePath));
                    var original = filter.sharedMesh;
                    string token = Guid.NewGuid().ToString("N");
                    string stem = "Successor " + token;
                    string successorPath = MeshFolder + stem + ".asset";
                    var successor = UnityEngine.Object.Instantiate(original);
                    successor.name = stem;
                    AssetDatabase.CreateAsset(successor, successorPath);
                    string successorGuid = MeshGuid(successor);
                    var flags = BindingFlags.NonPublic | BindingFlags.Instance;
                    var read = type.GetMethod("ReadMesh", flags);
                    var row = read.Invoke(a, new object[] { guid });
                    var fields = row.GetType();
                    fields.GetField("fileStem").SetValue(row, stem);
                    fields.GetField("token").SetValue(row, token);
                    fields.GetField("nested").SetValue(row, false);
                    type.GetMethod("RegisterMesh", flags).Invoke(a, new object[] { row, successorGuid });
                    bool Superseded(string id) => (bool)fields.GetField("superseded")
                        .GetValue(read.Invoke(a, new object[] { id }));
                    Assert.IsTrue(Superseded(guid));
                    Assert.IsFalse(Superseded(successorGuid));

                    if (damage == 10 || damage == 11)
                    {
                        var edited = damage == 10 ? original : successor;
                        var vertices = edited.vertices;
                        vertices[0] = Vector3.up * 7;
                        edited.vertices = vertices;
                        EditorUtility.SetDirty(edited);
                        AssetDatabase.SaveAssetIfDirty(edited);
                    }
                    if (damage == 12)
                        new GameObject("Local reference").AddComponent<MeshFilter>().sharedMesh = successor;
                    var originalVertices = original.vertices;
                    var successorVertices = successor.vertices;
                    var update = TwoSubmeshes();
                    BitConverter.GetBytes(2f).CopyTo(update, update.Length - 84 + 12);
                    if (damage == 13)
                    {
                        fields.GetField("superseded").SetValue(row, true);
                        fields.GetField("restoringGuid").SetValue(row, guid);
                        type.GetMethod("SaveMesh", flags).Invoke(a, new object[] { row });
                    }
                    if (damage == 14)
                    {
                        string moved = "Assets/Moved " + token + ".asset";
                        Assert.IsEmpty(AssetDatabase.MoveAsset(path, moved));
                        Assert.AreEqual(guid, AssetDatabase.AssetPathToGUID(moved));
                        // MoveAsset can give Unity a new managed wrapper. Pin the
                        // live renderer and native asset before delivery.
                        original = filter.sharedMesh;
                        Assert.IsTrue(original == AssetDatabase.LoadMainAssetAtPath(moved));
                    }
                    if (damage == 9 || damage == 13 || damage == 14)
                    {
                        Deliver(42, update);
                        a.FlushMeshAssets();
                        Assert.AreEqual(-2f, original.vertices[1].x);
                        Assert.IsFalse(Superseded(guid));
                        Assert.IsTrue(Superseded(successorGuid));
                    }
                    else
                    {
                        Assert.Throws<InvalidOperationException>(() => Deliver(42, update));
                        CollectionAssert.AreEqual(originalVertices, original.vertices);
                        Assert.IsTrue(Superseded(guid));
                        Assert.IsFalse(Superseded(successorGuid));
                    }
                    Assert.AreSame(go, a.Objects[42]);
                    Assert.AreSame(original, filter.sharedMesh);
                    Assert.AreSame(original, follower.sharedMesh);
                    Assert.AreSame(original, collider.sharedMesh);
                    if (damage == 14)
                    {
                        string moved = AssetDatabase.GetAssetPath(original);
                        Assert.AreEqual("Assets", System.IO.Path.GetDirectoryName(moved));
                        Assert.AreEqual(guid, AssetDatabase.AssetPathToGUID(moved));
                        Assert.IsEmpty(AssetDatabase.MoveAsset(moved, path)); // Restore the test cleanup scope.
                    }
                    Assert.AreEqual(guid, MeshGuid(original));
                    Assert.AreEqual(successorGuid, MeshGuid(successor));
                    CollectionAssert.AreEqual(successorVertices, successor.vertices);
                    return;
                }
                if (damage == 8)
                {
                    // Recreate a pre-migration catalog with an opaque token filename.
                    var flags = BindingFlags.NonPublic | BindingFlags.Instance;
                    var row = type.GetMethod("ReadMesh", flags).Invoke(a, new object[] { guid });
                    var fields = row.GetType();
                    fields.GetField("fileStem").SetValue(row, null);
                    fields.GetField("nested").SetValue(row, false);
                    string legacy = (string)fields.GetProperty("Path").GetValue(row);
                    Assert.IsEmpty(AssetDatabase.MoveAsset(path, legacy));
                    EditorPrefs.DeleteKey(journal + "mesh." + guid);
                    EditorPrefs.DeleteKey(journal + "nativeMeshes");
                    type.GetMethod("RegisterMesh", flags).Invoke(a, new object[] { row, guid });
                    MakeObject(a, 42, "Workshop Blockout");
                    Deliver(42, plain);
                    a.FlushMeshAssets();
                    var restored = filter.sharedMesh;
                    Assert.AreEqual(guid, MeshGuid(restored));
                    Assert.AreEqual("Workshop Blockout", restored.name);
                    string renamed = AssetDatabase.GetAssetPath(restored);
                    StringAssert.EndsWith("/Workshop Blockout.asset", renamed);
                    Assert.IsFalse(System.IO.File.Exists(legacy));
                    Assert.AreEqual(restored, follower.sharedMesh);
                    Assert.AreEqual(restored, collider.sharedMesh);
                    var saved = System.IO.File.GetLastWriteTimeUtc(renamed);
                    Deliver(42, plain);
                    a.FlushMeshAssets();
                    Assert.AreEqual(saved, System.IO.File.GetLastWriteTimeUtc(renamed));
                    return;
                }
                if (damage == 4)
                {
                    var flags = BindingFlags.NonPublic | BindingFlags.Instance;
                    var incidents = (System.Collections.IDictionary)type.GetField("incidents",
                        BindingFlags.NonPublic | BindingFlags.Static).GetValue(null);
                    int baseline = incidents.Count;
                    var stream = new LiveLinkStream();
                    var header = Encoding.UTF8.GetBytes("{\"t\":\"mesh\",\"id\":42,\"bin\":" + plain.Length + "}\n");
                    stream.Feed(header, header.Length);
                    stream.Feed(plain, plain.Length);
                    var message = stream.Next();
                    void Pump() => type.GetMethod("ApplyIncoming", flags).Invoke(a, new object[] {message});
                    var local = new Mesh { name = "Local edit" };
                    try
                    {
                        filter.sharedMesh = local;
                        Pump();
                        int count = a.Counts["mesh"];
                        Pump();
                        Assert.AreEqual(count, a.Counts["mesh"]);
                        Assert.AreEqual(baseline + 1, incidents.Count);
                        Assert.AreSame(local, filter.sharedMesh);
                        MakeObject(a, 44, "Independent wall");
                        Deliver(44, plain, source: "mesh_44");
                        Assert.IsTrue(a.Objects[44].GetComponent<MeshFilter>().sharedMesh);
                        filter.sharedMesh = null;
                        Pump();
                        Assert.AreEqual(baseline, incidents.Count);
                        Assert.AreEqual(guid, MeshGuid(filter.sharedMesh));
                        filter.sharedMesh = local;
                        Pump();
                        type.GetMethod("RetryMeshRepair", flags).Invoke(a, null);
                        Assert.AreEqual(baseline, incidents.Count);
                        filter.sharedMesh = null;
                    }
                    finally { UnityEngine.Object.DestroyImmediate(local); }
                }
                if (damage == 5)
                {
                    Send("{'t':'lod','id':42,'screen':[1,0.2]}");
                    Send("{'t':'lod','id':43,'screen':[1,0.2]}");
                    Deliver(42, plain, lod: true);
                    Deliver(43, plain, lod: true);
                    MeshFilter Lod(GameObject target) =>
                        target.GetComponent<LODGroup>().GetLODs()[1].renderers[0].GetComponent<MeshFilter>();
                    var firstLevel = Lod(go);
                    Assert.IsTrue(AssetDatabase.DeleteAsset(AssetDatabase.GetAssetPath(firstLevel.sharedMesh)));
                    Deliver(42, plain, lod: true);
                    Assert.AreSame(firstLevel, Lod(go));
                    Assert.IsTrue(firstLevel.sharedMesh);
                    Assert.AreSame(firstLevel.sharedMesh, Lod(a.Objects[43]).sharedMesh);
                    Assert.AreEqual("Wall_LOD1", firstLevel.sharedMesh.name);
                }
                if (damage == 1)
                    System.IO.File.Delete(path);
                else if (damage == 2 || damage == 6)
                    Assert.IsTrue(AssetDatabase.DeleteAsset(path));
                else
                {
                    filter.sharedMesh = null;
                    if (damage == 3)
                    {
                        string moved = path.Replace(".asset", " Moved.asset");
                        Assert.IsEmpty(AssetDatabase.MoveAsset(path, moved));
                        path = moved;
                    }
                }
                Deliver(42, plain);
                Assert.AreSame(go, a.Objects[42]);
                var mesh = filter.sharedMesh;
                Assert.IsTrue(mesh);
                Assert.AreSame(mesh, follower.sharedMesh);
                Assert.AreEqual(damage == 3 ? "Wall Moved" : "Wall", mesh.name);
                if (damage == 6)
                {
                    // Saved scene predates the completed catalog write.
                    filter.sharedMesh = follower.sharedMesh = null;
                    go.GetComponent<BlendityLink>().SetMeshAssetGuid(0, guid);
                    follower.GetComponent<BlendityLink>().SetBorrowedMesh(0, guid, null);
                    Deliver(42, plain);
                    Assert.AreSame(mesh, filter.sharedMesh);
                    Assert.AreSame(mesh, follower.sharedMesh);
                }
                if (damage == 7)
                {
                    var other = a.Objects[43].GetComponent<BlendityLink>();
                    other.SetMeshAssetGuid(1, guid);
                    filter.sharedMesh = null;
                    Assert.Throws<InvalidOperationException>(() => Deliver(42, plain));
                    Assert.IsTrue(filter.sharedMesh == null);
                    other.SetMeshAssetGuid(1, null);
                    Deliver(42, plain);
                }
                if (damage != 2 && damage != 6)
                {
                    Assert.AreEqual(guid, MeshGuid(mesh));
                    Assert.AreEqual(path, AssetDatabase.GetAssetPath(mesh));
                }
                var stamp = System.IO.File.GetLastWriteTimeUtc(AssetDatabase.GetAssetPath(mesh));
                Deliver(42, plain);
                Deliver(43, plain);
                Assert.AreSame(mesh, filter.sharedMesh);
                Assert.AreSame(mesh, follower.sharedMesh);
                Assert.AreEqual(1, go.GetComponentsInChildren<MeshCollider>().Length);
                Assert.AreSame(collider, go.GetComponentInChildren<MeshCollider>());
                Assert.AreSame(mesh, collider.sharedMesh);
                Assert.AreEqual(stamp, System.IO.File.GetLastWriteTimeUtc(AssetDatabase.GetAssetPath(mesh)));
            }
            finally
            {
                foreach (string guid in EditorPrefs.GetString(journal + "nativeMeshes", "").Split(','))
                {
                    var path = AssetDatabase.GUIDToAssetPath(guid);
                    if (path.StartsWith("Assets/Blendity Live Link/Meshes/", StringComparison.Ordinal))
                        AssetDatabase.DeleteAsset(path);
                    EditorPrefs.DeleteKey(journal + "mesh." + guid);
                }
                foreach (string suffix in new[] { "nativeMeshes", "44.created", "42.created", "43.created", "43.unlink", "42.mesh", "43.mesh", "42.max", "43.max" })
                    EditorPrefs.DeleteKey(journal + suffix);
                EditorPrefs.DeleteKey(key);
            }
        }

        [Test]
        public void ManagedMeshesKeepIdentityAndOnlyUpdateExplicitFollowers()
        {
            scenePath = AssetDatabase.GenerateUniqueAssetPath("Assets/BlendityManagedReplay.unity");
            Assert.IsTrue(EditorSceneManager.SaveScene(testScene, scenePath));
            var type = typeof(LiveLinkApplier);
            var key = (string)type.GetMethod("SceneKey", BindingFlags.Static | BindingFlags.NonPublic).Invoke(null, null);
            Assert.IsNotEmpty(key);
            const string pair = "p/b/s";
            string journal = key + "." + Hash128.Compute(pair) + ".";
            var a = new LiveLinkApplier();
            void Send(string text, byte[] bytes = null) => Apply(a, text.Replace('\'', '"'), bytes);
            void Deliver(int id, byte[] bytes, string mode = "follow", string source = "mesh_42", bool lod = false)
            {
                string header = lod ? "'t':'lodmesh','level':1" : "'t':'mesh'";
                Send("{" + header + ",'id':" + id + ",'meshSource':'" + source + "','instanceMode':'" +
                    mode + "','bin':" + bytes.Length + "}", bytes);
            }
            try
            {
                EditorPrefs.SetString(key, pair);
                var hello = (byte[])type.GetMethod("Hello", BindingFlags.Instance | BindingFlags.NonPublic).Invoke(a, null);
                StringAssert.Contains("managed127=1", Encoding.UTF8.GetString(hello));
                Assert.LessOrEqual(hello.Length, 512);
                string peer = "'peer':'" + a.Peer + "','session':'xx'";
                Send("{'t':'ll125','v':1,'ready':true,'scene':'s'," + peer + "}");
                Send("{'t':'sync126','project':'p','branch':'b','scene':'s','mode':'protect'," + peer + "}");
                Send("{'t':'sync','objects':2}");
                MakeObject(a, 42, "Wall");
                MakeObject(a, 43, "Second wall");
                Send("{'t':'sync_end'}");
                var plain = TwoSubmeshes();
                var chart = TwoSubmeshes(true);
                var second = a.Objects[43];
                var artist = second.AddComponent<BoxCollider>();
                second.transform.localPosition = Vector3.right;
                var follower = second.GetComponent<MeshFilter>();
                Assert.Throws<InvalidOperationException>(() => Deliver(43, plain, source: "mesh_99"));
                Assert.Throws<FormatException>(() => Deliver(43, plain, source: "mesh_042"));
                Assert.Throws<FormatException>(() => Deliver(43, plain, "unknown"));
                Assert.IsNull(follower.sharedMesh);
                Deliver(42, plain);
                var active = a.Objects[42].GetComponent<MeshFilter>().sharedMesh;
                Assert.IsTrue(AssetDatabase.TryGetGUIDAndLocalFileIdentifier(active, out string guid, out long local));
                Assert.Throws<InvalidOperationException>(() => Deliver(43, chart));
                Assert.IsNull(follower.sharedMesh);
                Deliver(43, plain);
                Assert.AreSame(active, follower.sharedMesh);
                Assert.AreEqual(guid, EditorPrefs.GetString(journal + "nativeMeshes"));
                var outside = new GameObject("Unrelated", typeof(MeshFilter));
                try
                {
                    outside.GetComponent<MeshFilter>().sharedMesh = active;
                    Assert.Throws<InvalidOperationException>(() => Deliver(42, chart));
                    Assert.IsEmpty(active.uv2);
                }
                finally { UnityEngine.Object.DestroyImmediate(outside); }
                Deliver(42, chart);
                Assert.AreSame(active, follower.sharedMesh);
                Assert.AreEqual(new Vector2(.25f, .5f), follower.sharedMesh.uv2[0]);
                Assert.IsTrue(AssetDatabase.TryGetGUIDAndLocalFileIdentifier(active, out string updated, out long file));
                Assert.AreEqual(guid, updated);
                Assert.AreEqual(local, file);

                // Per-placement revision 3 can still advance after the owner's revision 5.
                // The shared asset must remain at the owner's geometry.
                void Final(int id, int source, int revision, byte[] bytes, string mode = "follow")
                {
                    Send("{'t':'mesh','id':" + id + ",'bin':" + bytes.Length + ",'meshSource':'mesh_" +
                        source + "','instanceMode':'" + mode + "'," + peer +
                        ",'revision126':{'type':'revision126','project':'p','branch':'b','scene':'s','object':'" +
                        id + "','component':'mesh','asset':'','op':'final','revision':'" + revision + "'}}", bytes);
                }
                string previous = EditorPrefs.GetString(journal + "42.mesh");
                Send("{'t':'mesh','id':42,'bin':" + plain.Length + ",'meshSource':'mesh_42'," +
                    "'history127':true,'prepare127':true,'instanceMode':'follow'," + peer +
                    ",'revision126':{'type':'revision126','project':'p','branch':'b','scene':'s','object':'42'," +
                    "'component':'mesh','asset':'','op':'preview','revision':'5'}}", plain);
                Assert.AreEqual(previous, EditorPrefs.GetString(journal + "42.mesh"));
                Assert.AreSame(active, follower.sharedMesh);
                Assert.IsNotEmpty(active.uv2);
                Final(42, 42, 5, chart);
                Assert.Throws<InvalidOperationException>(() => Final(43, 42, 3, plain));
                Assert.IsNotEmpty(active.uv2);
                Final(43, 42, 3, chart);
                Final(42, 42, 6, chart, "frozen");
                Assert.Throws<InvalidOperationException>(() => Final(43, 43, 4, plain));
                Assert.IsNotEmpty(active.uv2);
                Final(43, 43, 7, plain);
                var first = a.Objects[42].GetComponent<MeshFilter>();
                Assert.AreNotSame(active, first.sharedMesh);
                Assert.IsNotEmpty(first.sharedMesh.uv2);
                Assert.AreSame(active, follower.sharedMesh);
                Assert.IsEmpty(active.uv2);
                Assert.AreEqual(guid, second.GetComponent<BlendityLink>().MeshAssetGuid(0));
                Assert.AreEqual(guid, AssetDatabase.AssetPathToGUID(AssetDatabase.GetAssetPath(active)));
                Final(42, 42, 8, chart);
                Assert.AreSame(active, first.sharedMesh);
                Assert.AreSame(active, follower.sharedMesh);
                Assert.AreEqual(guid, first.GetComponent<BlendityLink>().MeshAssetGuid(0));
                Assert.IsNotEmpty(active.uv2);

                Send("{'t':'lod','id':42,'screen':[1,0.2]}");
                Send("{'t':'lod','id':43,'screen':[1,0.2]}");
                Deliver(42, plain, lod: true);
                Deliver(43, plain, lod: true);
                string lodGuid = a.Objects[42].GetComponent<BlendityLink>().MeshAssetGuid(1);
                var level = Array.Find(second.GetComponentsInChildren<MeshFilter>(true), f => f != follower);
                Assert.AreEqual(lodGuid, AssetDatabase.AssetPathToGUID(AssetDatabase.GetAssetPath(level.sharedMesh)));
                Deliver(43, chart, "frozen");
                var frozen = follower.sharedMesh;
                Assert.AreNotSame(active, frozen);
                Deliver(42, plain);
                Deliver(42, chart, lod: true);
                Assert.IsEmpty(active.uv2);
                Assert.IsEmpty(level.sharedMesh.uv2);
                Assert.IsNotEmpty(frozen.uv2);
                Deliver(43, plain);
                Deliver(43, chart, lod: true);
                Assert.AreSame(active, follower.sharedMesh);
                Assert.IsNotEmpty(level.sharedMesh.uv2);
                Deliver(43, plain, "unlinked");
                var detached = follower.sharedMesh;
                Deliver(42, chart);
                Deliver(43, chart);
                Assert.AreSame(detached, follower.sharedMesh);
                Assert.IsEmpty(detached.uv2);
                Assert.AreEqual(Vector3.right, second.transform.localPosition);
                Assert.AreSame(artist, second.GetComponent<BoxCollider>());
                Assert.AreEqual(guid + "," + lodGuid, EditorPrefs.GetString(journal + "nativeMeshes"));

                // A new source must never take the old asset from an omitted placement.
                for (int id = 44; id <= 47; ++id)
                {
                    MakeObject(a, id, "Peer " + id);
                    Deliver(id, chart);
                }
                var elected = a.Objects[44].GetComponent<MeshFilter>();
                var peerFilter = a.Objects[45].GetComponent<MeshFilter>();
                var peerCollider = peerFilter.gameObject.AddComponent<BoxCollider>();
                peerFilter.transform.localPosition = Vector3.up;
                Deliver(46, chart, "frozen");
                var held = a.Objects[46].GetComponent<MeshFilter>().sharedMesh;
                Final(47, 47, 9, plain); // Independent split while 42 is still present.
                var separate = a.Objects[47].GetComponent<MeshFilter>().sharedMesh;
                Assert.AreNotSame(active, separate);
                Assert.IsEmpty(separate.uv2);
                Assert.IsNotEmpty(active.uv2);
                Send("{'t':'inventory126','project':'p','branch':'b','scene':'s','mode':'protect'," +
                    peer + ",'revision':'10','objects':['44','45','46','47']}");
                Final(44, 44, 11, plain);
                var replacement = elected.sharedMesh;
                Assert.AreNotSame(active, replacement);
                Assert.IsEmpty(replacement.uv2);
                Assert.AreSame(active, first.sharedMesh);
                Assert.AreSame(active, peerFilter.sharedMesh);
                Assert.IsNotEmpty(active.uv2);
                Assert.AreEqual(guid, AssetDatabase.AssetPathToGUID(AssetDatabase.GetAssetPath(active)));
                peerFilter.sharedMesh = separate;
                Assert.Throws<FormatException>(() => Final(45, 44, 12, plain));
                Assert.AreSame(separate, peerFilter.sharedMesh);
                peerFilter.sharedMesh = active;
                Final(45, 44, 12, plain);
                Assert.AreSame(replacement, peerFilter.sharedMesh);
                Final(44, 44, 13, chart);
                Assert.IsNotEmpty(peerFilter.sharedMesh.uv2);
                Send("{'t':'delete','id':44,'mode':'protect'," + peer +
                    ",'revision126':{'type':'revision126','project':'p','branch':'b','scene':'s'," +
                    "'object':'44','component':'root','asset':'','op':'delete','revision':'14'}}");
                Final(45, 45, 15, plain);
                Assert.AreNotSame(replacement, peerFilter.sharedMesh);
                Assert.IsEmpty(peerFilter.sharedMesh.uv2);
                Assert.AreSame(replacement, elected.sharedMesh);
                Assert.IsNotEmpty(replacement.uv2);
                Assert.AreSame(held, a.Objects[46].GetComponent<MeshFilter>().sharedMesh);
                Assert.IsNotEmpty(held.uv2);
                Assert.AreSame(detached, follower.sharedMesh);
                Assert.AreSame(peerCollider, peerFilter.GetComponent<BoxCollider>());
                Assert.AreEqual(Vector3.up, peerFilter.transform.localPosition);

                // Hold the final until the renderer disappears, keeping its filter and mesh.
                var priorMesh = peerFilter.sharedMesh;
                string Guarded(bool prepare) =>
                    "{'t':'mesh','id':45,'bin':" + chart.Length + ",'meshSource':'mesh_45'," +
                    "'history127':true,'guard127':true,'instanceMode':'follow'," + peer +
                    (prepare ? ",'prepare127':true" : "") +
                    ",'revision126':{'type':'revision126','project':'p','branch':'b','scene':'s','object':'45'," +
                    "'component':'mesh','asset':'','op':'" + (prepare ? "preview" : "final") + "','revision':'16'}}";
                Send(Guarded(true), chart);
                UnityEngine.Object.DestroyImmediate(peerFilter.GetComponent<MeshRenderer>());
                Send(Guarded(false), chart);
                Assert.AreEqual("16/rejected/mesh", EditorPrefs.GetString(journal + "45.mesh"));
                Assert.AreSame(priorMesh, peerFilter.sharedMesh);
                peerFilter.gameObject.AddComponent<MeshRenderer>();
                Send(Guarded(false), chart);
                Assert.AreSame(priorMesh, peerFilter.sharedMesh);
                Assert.IsEmpty(priorMesh.uv2);
            }
            finally
            {
                foreach (string guid in EditorPrefs.GetString(journal + "nativeMeshes", "").Split(','))
                {
                    var path = AssetDatabase.GUIDToAssetPath(guid);
                    if (path.StartsWith("Assets/Blendity Live Link/Meshes/", StringComparison.Ordinal))
                        AssetDatabase.DeleteAsset(path);
                    EditorPrefs.DeleteKey(journal + "mesh." + guid);
                }
                foreach (string suffix in new[] { "nativeMeshes", "42.created", "43.created", "43.unlink", "42.mesh", "43.mesh", "42.max", "43.max" })
                    EditorPrefs.DeleteKey(journal + suffix);
                foreach (int id in new[] { 44, 45, 46, 47 })
                    foreach (string suffix in new[] { ".created", ".mesh", ".max", ".root" })
                        EditorPrefs.DeleteKey(journal + id + suffix);
                EditorPrefs.DeleteKey(journal + "inventory");
                EditorPrefs.DeleteKey(key);
            }
        }
    }
}
