// SPDX-License-Identifier: GPL-2.0-or-later
using System.Collections;
using System.Collections.Generic;
using System.Linq;
using NUnit.Framework;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.TestTools;

namespace Blendity.LiveLink.Tests
{
    public partial class ReplayTests
    {
        [UnityTest]
        public IEnumerator ReconnectAfterReloadWaitsForEditorAndKeepsDirtySceneUnpublished()
        {
            const System.Reflection.BindingFlags stat = System.Reflection.BindingFlags.Static |
                System.Reflection.BindingFlags.NonPublic;
            var client = typeof(LiveLinkClient);
            var ready = client.GetField("editorReady", stat);
            var resume = client.GetField("resumePort", stat);
            var watch = client.GetMethod("Watch", stat);
            var server = new System.Net.Sockets.TcpListener(System.Net.IPAddress.Loopback, 0);
            bool held = LiveLinkClient.Held;
            bool wasReady = (bool)ready.GetValue(null);
            scenePath = AssetDatabase.GenerateUniqueAssetPath("Assets/DirtyReconnect.unity");
            Assert.IsTrue(EditorSceneManager.SaveScene(testScene, scenePath));
            string key = (string)typeof(LiveLinkApplier).GetMethod("SceneKey", stat).Invoke(null, null);
            string pair = "dirty" + System.Guid.NewGuid().ToString("N") + "/main/s";
            server.Start();
            try
            {
                LiveLinkClient.Disconnect();
                LiveLinkClient.Held = false;
                EditorPrefs.SetString(key, pair);
                new GameObject("Unsaved placement");
                EditorSceneManager.MarkSceneDirty(testScene);
                ready.SetValue(null, false);
                resume.SetValue(null, ((System.Net.IPEndPoint)server.LocalEndpoint).Port);
                watch.Invoke(null, null);
                Assert.IsFalse(LiveLinkClient.Busy);
                Assert.IsFalse(server.Pending());
                Assert.IsNull(GameObject.Find(LiveLinkApplier.RootName));
                ready.SetValue(null, true);
                double deadline = EditorApplication.timeSinceStartup + 10;
                while ((!server.Pending() || !LiveLinkClient.Connected) && EditorApplication.timeSinceStartup < deadline)
                    yield return null;
                Assert.IsTrue(server.Pending() && LiveLinkClient.Connected, LiveLinkClient.Status);
                using (var socket = server.AcceptTcpClient())
                {
                    socket.ReceiveTimeout = 2000;
                    var reader = new System.IO.StreamReader(socket.GetStream());
                    StringAssert.Contains("\"pair126\":\"" + pair + "\"", reader.ReadLine());
                    var cache = typeof(NativeReferences).Assembly.GetType("Blendity.LiveLink.SavedReferences");
                    var current = cache.GetField("current", stat).GetValue(null);
                    Assert.IsNotNull(current);
                    Assert.IsFalse((bool)cache.GetProperty("HasSnapshot").GetValue(current));
                    Assert.IsTrue(testScene.isDirty);
                    Assert.IsNull(GameObject.Find(LiveLinkApplier.RootName));
                    LiveLinkClient.Hold();
                    Assert.IsFalse(LiveLinkClient.Busy);
                    Assert.IsNull(LiveLinkClient.Applier);
                    Assert.IsNull(reader.ReadLine());
                }
            }
            finally
            {
                LiveLinkClient.Disconnect();
                LiveLinkClient.Held = held;
                ready.SetValue(null, wasReady);
                EditorPrefs.DeleteKey(key);
                server.Stop();
            }
        }

        [UnityTest]
        public IEnumerator RemoteCloseBeforePairAcknowledgementLeavesCleanSceneWithoutRoot()
        {
            var server = new System.Net.Sockets.TcpListener(System.Net.IPAddress.Loopback, 0);
            bool held = LiveLinkClient.Held;
            bool auto = LiveLinkClient.AutoConnect;
            scenePath = AssetDatabase.GenerateUniqueAssetPath("Assets/RemoteClose.unity");
            Assert.IsTrue(EditorSceneManager.SaveScene(testScene, scenePath));
            string key = (string)typeof(LiveLinkApplier).GetMethod("SceneKey",
                System.Reflection.BindingFlags.Static | System.Reflection.BindingFlags.NonPublic).Invoke(null, null);
            string pair = "close" + System.Guid.NewGuid().ToString("N") + "/main/s";
            server.Start();
            try
            {
                LiveLinkClient.AutoConnect = false;
                EditorPrefs.SetString(key, pair);
                Assert.IsTrue(LiveLinkClient.Connect(((System.Net.IPEndPoint)server.LocalEndpoint).Port));
                double deadline = EditorApplication.timeSinceStartup + 10;
                while ((!server.Pending() || !LiveLinkClient.Connected) && EditorApplication.timeSinceStartup < deadline)
                    yield return null;
                Assert.IsTrue(server.Pending() && LiveLinkClient.Connected, LiveLinkClient.Status);
                using (var socket = server.AcceptTcpClient())
                {
                    socket.ReceiveTimeout = 2000;
                    var reader = new System.IO.StreamReader(socket.GetStream());
                    StringAssert.Contains("\"pair126\":\"" + pair + "\"", reader.ReadLine());
                    Assert.IsNull(GameObject.Find(LiveLinkApplier.RootName));
                    Assert.IsFalse(testScene.isDirty);
                }
                while (LiveLinkClient.Busy && EditorApplication.timeSinceStartup < deadline) yield return null;
                Assert.IsFalse(LiveLinkClient.Busy);
                Assert.IsNull(LiveLinkClient.Applier);
                Assert.IsNull(GameObject.Find(LiveLinkApplier.RootName));
                Assert.IsFalse(testScene.isDirty);
            }
            finally
            {
                LiveLinkClient.Disconnect();
                LiveLinkClient.Held = held;
                LiveLinkClient.AutoConnect = auto;
                EditorPrefs.DeleteKey(key);
                server.Stop();
            }
        }

        [UnityTest]
        public IEnumerator ConflictingPairSendsNothingAndLeavesCleanSceneWithoutRoot()
        {
            var server = new System.Net.Sockets.TcpListener(System.Net.IPAddress.Loopback, 0);
            bool held = LiveLinkClient.Held;
            scenePath = AssetDatabase.GenerateUniqueAssetPath("Assets/PairConflict.unity");
            Assert.IsTrue(EditorSceneManager.SaveScene(testScene, scenePath));
            string key = (string)typeof(LiveLinkApplier).GetMethod("SceneKey",
                System.Reflection.BindingFlags.Static | System.Reflection.BindingFlags.NonPublic).Invoke(null, null);
            string pair = "conflict" + System.Guid.NewGuid().ToString("N") + "/main/s";
            string owner = "Blendity.PairOwner." + Hash128.Compute(pair);
            server.Start();
            try
            {
                EditorPrefs.SetString(key, pair);
                EditorPrefs.SetString(owner, "other-scene");
                Assert.IsTrue(LiveLinkClient.Connect(((System.Net.IPEndPoint)server.LocalEndpoint).Port));
                double deadline = EditorApplication.timeSinceStartup + 10;
                while ((!server.Pending() || LiveLinkClient.Busy) && EditorApplication.timeSinceStartup < deadline)
                    yield return null;
                Assert.IsTrue(server.Pending() && !LiveLinkClient.Busy, LiveLinkClient.Status);
                Assert.IsTrue(LiveLinkClient.Held);
                Assert.IsNull(LiveLinkClient.Applier);
                Assert.IsNull(GameObject.Find(LiveLinkApplier.RootName));
                Assert.IsFalse(testScene.isDirty);
                using (var socket = server.AcceptTcpClient())
                {
                    socket.ReceiveTimeout = 2000;
                    Assert.AreEqual(-1, socket.GetStream().ReadByte());
                }
            }
            finally
            {
                LiveLinkClient.Disconnect();
                LiveLinkClient.Held = held;
                EditorPrefs.DeleteKey(key);
                EditorPrefs.DeleteKey(owner);
                server.Stop();
            }
        }

        [UnityTest]
        public IEnumerator UnitySendsOneSaveNoticeAndOnlyChangedNativePlacements()
        {
            var server = new System.Net.Sockets.TcpListener(System.Net.IPAddress.Loopback, 0);
            bool held = LiveLinkClient.Held;
            scenePath = AssetDatabase.GenerateUniqueAssetPath("Assets/SaveWire.unity");
            manualMeshPath = AssetDatabase.GenerateUniqueAssetPath("Assets/SaveWire.asset");
            var mesh = new Mesh { vertices = new[] { Vector3.zero, Vector3.right, Vector3.up },
                                  triangles = new[] { 0, 1, 2 } };
            AssetDatabase.CreateAsset(mesh, manualMeshPath);
            var wall = new GameObject("Wall", typeof(MeshFilter), typeof(MeshRenderer));
            wall.GetComponent<MeshFilter>().sharedMesh = mesh;
            Object.Instantiate(wall).name = "Floor";
            Assert.IsTrue(EditorSceneManager.SaveScene(testScene, scenePath));
            string project = "save" + System.Guid.NewGuid().ToString("N");
            string pair = project + "/main/s";
            string owner = "Blendity.PairOwner." + Hash128.Compute(pair);
            string key = (string)typeof(LiveLinkApplier).GetMethod("SceneKey",
                System.Reflection.BindingFlags.Static | System.Reflection.BindingFlags.NonPublic).Invoke(null, null);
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
                    socket.ReceiveTimeout = 2000;
                    var reader = new System.IO.StreamReader(socket.GetStream());
                    string hello = reader.ReadLine();
                    StringAssert.Contains("save1549=1", hello);
                    StringAssert.Contains("\"pair126\":\"" + pair + "\"", hello);
                    var a = LiveLinkClient.Applier;
                    void Send(string text) => Apply(a, text.Replace((char)39, '"'));
                    string peer = "'peer':'" + a.Peer + "','session':'live','scene':'s'";
                    string session = peer + ",'project':'" + project + "','branch':'main'";
                    Send("{'t':'ll125','v':1,'ready':true," + peer + "}");
                    Assert.IsNull(GameObject.Find(LiveLinkApplier.RootName));
                    Send("{'t':'sync126','mode':'protect'," + session + "}");
                    Assert.IsNotNull(GameObject.Find(LiveLinkApplier.RootName));
                    Send("{'t':'save1549','epoch':'run1','autosaves':false}");
                    void Poll(int ticket, int count, int removed, bool ack = true)
                    {
                        Send("{'t':'referencePoll127','request':'" + ticket + "','offset':0,'packed127':1," + session + "}");
                        string line = reader.ReadLine();
                        StringAssert.Contains("referenceChunk127", line);
                        var json = MiniJson.Parse(line) as Dictionary<string, object>;
                        byte[] data = System.Convert.FromBase64String((string)json["data"]);
                        Assert.AreEqual(count, System.BitConverter.ToInt32(data, 4));
                        Assert.AreEqual(removed, System.BitConverter.ToInt32(data, 8));
                        if (ack) Send("{'t':'savedAck1549','request':'" + ticket + "'}");
                    }
                    Poll(1, 2, 0);
                    wall.transform.position = Vector3.right;
                    Assert.IsTrue(LiveLinkSceneSave.SaveAutomatically(testScene));
                    wall.transform.position = Vector3.zero;
                    for (int i = 0; i < 10; ++i) Assert.IsTrue(EditorSceneManager.SaveScene(testScene));
                    Poll(2, 0, 0);
                    wall.transform.position = 2 * Vector3.right;
                    Assert.IsTrue(EditorSceneManager.SaveScene(testScene));
                    StringAssert.Contains("saved1549", reader.ReadLine());
                    wall.transform.position = 3 * Vector3.right;
                    Poll(3, 1, 0, false);
                    Send("{'t':'savedAck1549','request':'2'}");
                    Poll(4, 1, 0);
                    Poll(5, 0, 0);
                    Undo.DestroyObjectImmediate(wall);
                    yield return null;
                    yield return null;
                    Assert.IsTrue(EditorSceneManager.SaveScene(testScene));
                    StringAssert.Contains("saved1549", reader.ReadLine());
                    Poll(6, 0, 1);
                    Poll(7, 0, 0);
                }
            }
            finally
            {
                LiveLinkClient.Disconnect();
                LiveLinkClient.Held = held;
                EditorPrefs.DeleteKey(key);
                EditorPrefs.DeleteKey(owner);
                server.Stop();
            }
        }

        [Test]
        public void OnlySavedNativeChangesLeaveUnityAndStayFrozenUntilAcknowledged()
        {
            manualMeshPath = AssetDatabase.GenerateUniqueAssetPath("Assets/NativeWall.asset");
            var mesh = new Mesh { vertices = new[] { Vector3.zero, Vector3.right, Vector3.up },
                                  triangles = new[] { 0, 1, 2 } };
            AssetDatabase.CreateAsset(mesh, manualMeshPath);
            var wall = new GameObject("Saved wall", typeof(MeshFilter), typeof(MeshRenderer));
            wall.GetComponent<MeshFilter>().sharedMesh = mesh;
            Object.Instantiate(wall).name = "Unchanged";
            scenePath = AssetDatabase.GenerateUniqueAssetPath("Assets/NativeWall.unity");
            Assert.IsTrue(EditorSceneManager.SaveScene(testScene, scenePath));
            var type = typeof(NativeReferences).Assembly.GetType("Blendity.LiveLink.SavedReferences");
            var cache = type.GetMethod("Prepare").Invoke(null, new object[] { testScene });
            void Bind(string epoch, bool automatic) =>
                type.GetMethod("Bind").Invoke(cache, new object[] { "project/main/test", epoch, automatic });
            object Pending() => type.GetMethod("Pending").Invoke(cache, null);
            void Ack(object page) => type.GetMethod("Acknowledge").Invoke(cache, new[] { page });
            List<NativeReferences.Row> Rows(object page)
            {
                var rows = new List<NativeReferences.Row>();
                page.GetType().GetMethod("Emit").Invoke(page, new object[] {
                    new System.Action<NativeReferences.Row>(rows.Add), new System.Action(() => {}) });
                return rows;
            }
            try
            {
                Bind("first", false);
                var baseline = Pending();
                Assert.AreEqual(2, Rows(baseline).Count);
                Ack(baseline);
                for (int i = 0; i < 10; ++i)
                {
                    Assert.IsTrue(EditorSceneManager.SaveScene(testScene));
                    Assert.IsEmpty(Rows(Pending()));
                }
                wall.transform.position = Vector3.right;
                Assert.IsTrue(LiveLinkSceneSave.SaveAutomatically(testScene));
                Assert.IsEmpty(Rows(Pending()));
                wall.transform.position = Vector3.right * 2;
                Assert.IsTrue(EditorSceneManager.SaveScene(testScene));
                var sent = Pending();
                wall.transform.position = Vector3.right * 3;
                Bind("first", false);
                Assert.AreEqual(2, Rows(Pending()).Single().world[12]);
                Bind("first", true);
                Assert.IsTrue(LiveLinkSceneSave.SaveAutomatically(testScene));
                Assert.AreEqual(2, Rows(sent).Single().world[12]);
                Ack(sent);
                Assert.AreEqual(3, Rows(Pending()).Single().world[12]);
                Ack(Pending());
                Bind("first", true);
                Assert.IsEmpty(Rows(Pending()));
                Bind("new-server", true);
                Assert.AreEqual(2, Rows(Pending()).Count);
            }
            finally { type.GetMethod("Close").Invoke(null, new object[] { testScene }); }
        }

        [Test]
        public void DirtyReopenSharesOnlyVerifiedSavedPrefabRows()
        {
            manualMeshPath = AssetDatabase.GenerateUniqueAssetPath("Assets/CatchupTriangle.asset");
            var mesh = new Mesh { vertices = new[] { Vector3.zero, Vector3.right, Vector3.up },
                                  triangles = new[] { 0, 1, 2 } };
            AssetDatabase.CreateAsset(mesh, manualMeshPath);
            string prefabPath = AssetDatabase.GenerateUniqueAssetPath("Assets/CatchupWall.prefab");
            scenePath = AssetDatabase.GenerateUniqueAssetPath("Assets/CatchupRoom.unity");
            var type = typeof(NativeReferences).Assembly.GetType("Blendity.LiveLink.SavedReferences");
            string key = "", pair = "catchup" + System.Guid.NewGuid().ToString("N") + "/main/room";
            string sessionKey = "Blendity.SavedRows." + Hash128.Compute(Application.dataPath + "/" + scenePath);
            object Prepare() => type.GetMethod("Prepare").Invoke(null, new object[] { testScene });
            void Close() => type.GetMethod("Close").Invoke(null, new object[] { testScene });
            bool Ready(object cache) => (bool)type.GetProperty("HasSnapshot").GetValue(cache);
            void Bind(object cache, string epoch) => type.GetMethod("Bind").Invoke(cache, new object[] { pair, epoch, false });
            object Pending(object cache) => type.GetMethod("Pending").Invoke(cache, null);
            List<NativeReferences.Row> Rows(object page)
            {
                var rows = new List<NativeReferences.Row>();
                page.GetType().GetMethod("Emit").Invoke(page, new object[] {
                    new System.Action<NativeReferences.Row>(rows.Add), new System.Action(() => {}) });
                return rows;
            }
            try
            {
                var template = new GameObject("Wall", typeof(MeshFilter), typeof(MeshRenderer));
                template.GetComponent<MeshFilter>().sharedMesh = mesh;
                var prefab = PrefabUtility.SaveAsPrefabAsset(template, prefabPath);
                Object.DestroyImmediate(template);
                var wall = (GameObject)PrefabUtility.InstantiatePrefab(prefab, testScene);
                Assert.IsTrue(EditorSceneManager.SaveScene(testScene, scenePath));
                key = (string)typeof(LiveLinkApplier).GetMethod("SceneKey",
                    System.Reflection.BindingFlags.Static | System.Reflection.BindingFlags.NonPublic).Invoke(null, null);
                EditorPrefs.SetString(key, pair);
                Assert.IsTrue(Ready(Prepare()));
                // Save the tracked room while another additive room is active,
                // before the tracked room has any eligible session fingerprint.
                var other = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Additive);
                string otherPath = AssetDatabase.GenerateUniqueAssetPath("Assets/CatchupOther.unity");
                try
                {
                    if (UnityEngine.SceneManagement.SceneManager.GetActiveScene() != other)
                        Assert.IsTrue(UnityEngine.SceneManagement.SceneManager.SetActiveScene(other));
                    Assert.IsTrue(EditorSceneManager.SaveScene(other, otherPath));
                    var otherCache = type.GetMethod("Prepare").Invoke(null, new object[] { other });
                    Assert.IsTrue(Ready(otherCache));
                    wall.transform.position = Vector3.right * 2;
                    Assert.IsTrue(LiveLinkSceneSave.SaveAutomatically(testScene));
                }
                finally
                {
                    UnityEngine.SceneManagement.SceneManager.SetActiveScene(testScene);
                    EditorSceneManager.CloseScene(other, true);
                    AssetDatabase.DeleteAsset(otherPath);
                }
                Close();
                Assert.IsFalse(Ready(Prepare()));
                wall.name = "Saved wall";
                wall.transform.position = Vector3.right * 4;
                Assert.IsTrue(EditorSceneManager.SaveScene(testScene));
                Assert.IsTrue(EditorSceneManager.CloseScene(testScene, true));
                testScene = EditorSceneManager.OpenScene(scenePath, OpenSceneMode.Additive);
                UnityEngine.SceneManagement.SceneManager.SetActiveScene(testScene);
                wall = testScene.GetRootGameObjects().Single(go => go.name == "Saved wall");
                var generated = new GameObject("Generated", typeof(BlendityLink), typeof(MeshFilter), typeof(MeshRenderer));
                generated.GetComponent<MeshFilter>().sharedMesh = mesh;
                EditorSceneManager.MarkSceneDirty(testScene);
                var cache = Prepare();
                Assert.IsTrue(Ready(cache));
                Assert.AreSame(cache, Prepare());
                Bind(cache, "first");
                var page = Pending(cache);
                var row = Rows(page).Single();
                Assert.AreEqual("Saved wall", row.name);
                Assert.AreEqual(4f, row.groupWorld[12]);
                Assert.IsEmpty((List<string>)page.GetType().GetField("Removed").GetValue(page));
                type.GetMethod("Acknowledge").Invoke(cache, new[] { page });
                wall.transform.position = Vector3.right * 7;
                Bind(cache, "first");
                Assert.IsEmpty(Rows(Pending(cache)));
                Bind(cache, "reconnect");
                Assert.AreEqual(4f, Rows(Pending(cache)).Single().groupWorld[12]);

                Close();
                Assert.IsFalse(Ready(Prepare()));
                Assert.IsFalse(Ready(Prepare()));
                wall.transform.position = Vector3.right * 4;
                Close();
                var vertices = mesh.vertices;
                mesh.vertices = new[] { Vector3.zero, Vector3.right * 2, Vector3.up };
                Assert.IsFalse(Ready(Prepare()));
                mesh.vertices = vertices;
                Close();
                EditorPrefs.SetString(key, pair + "2");
                Assert.IsFalse(Ready(Prepare()));
                EditorPrefs.SetString(key, pair);
                Close();
                var incomplete = new GameObject("Missing mesh", typeof(MeshFilter), typeof(MeshRenderer));
                Assert.IsFalse(Ready(Prepare()));
                Object.DestroyImmediate(incomplete);
                Close();
                var file = System.IO.File.ReadAllBytes(scenePath);
                try
                {
                    System.IO.File.AppendAllText(scenePath, "\n");
                    Assert.IsFalse(Ready(Prepare()));
                }
                finally { System.IO.File.WriteAllBytes(scenePath, file); }
                Close();
                cache = Prepare();
                Assert.IsTrue(Ready(cache));
                Bind(cache, "manual");
                wall.transform.position = Vector3.right * 9;
                Assert.IsTrue(LiveLinkSceneSave.SaveAutomatically(testScene));
                Assert.AreEqual(4f, Rows(Pending(cache)).Single().groupWorld[12]);
                Close();
                Assert.IsFalse(Ready(Prepare()));
                EditorSceneManager.MarkSceneDirty(testScene);
                Assert.IsFalse(Ready(Prepare()));
                Assert.IsTrue(EditorSceneManager.SaveScene(testScene));
                Assert.AreEqual(9f, Rows(Pending(Prepare())).Single().groupWorld[12]);

                // Capture accepts both placements, but the UTF-8 header of the
                // second exceeds the wire limit even though its mesh is small.
                var oversized = (GameObject)PrefabUtility.InstantiatePrefab(prefab, testScene);
                oversized.name = new string('界', 22000);
                Assert.IsTrue(EditorSceneManager.SaveScene(testScene));
                var parts = Rows(Pending(Prepare()));
                Assert.AreEqual(2, parts.Count);
                var transfer = new ReferenceTransfer();
                var packed = typeof(ReferenceTransfer).GetMethod("Packed",
                    System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic);
                var bytes = (byte[])packed.Invoke(transfer, new object[] {
                    new System.Action<System.Action<NativeReferences.Row>>(parts.ForEach), null });
                Assert.AreEqual(1, System.BitConverter.ToInt32(bytes, 4));
                Assert.AreEqual(1, System.BitConverter.ToInt32(bytes, 12));
                Close();
                EditorSceneManager.MarkSceneDirty(testScene);
                Assert.IsFalse(Ready(Prepare()));
            }
            finally
            {
                Close();
                if (key != "") EditorPrefs.DeleteKey(key);
                SessionState.EraseString(sessionKey);
                AssetDatabase.DeleteAsset(prefabPath);
            }
        }

        [Test]
        public void PairingPreservesOwnershipAcrossCopiesAndRequiresApprovalForLegacyObjects()
        {
            const System.Reflection.BindingFlags stat = System.Reflection.BindingFlags.Static |
                System.Reflection.BindingFlags.NonPublic;
            const System.Reflection.BindingFlags inst = System.Reflection.BindingFlags.Instance |
                System.Reflection.BindingFlags.NonPublic;
            var type = typeof(LiveLinkApplier);
            var folder = new System.IO.DirectoryInfo(Application.dataPath).Parent.Name;
            scenePath = AssetDatabase.GenerateUniqueAssetPath("Assets/" + folder + ".unity");
            Assert.IsTrue(EditorSceneManager.SaveScene(testScene, scenePath));
            string key = (string)type.GetMethod("SceneKey", stat).Invoke(null, null);
            Assert.IsNotEmpty(key);
            string pair = "proof" + System.Guid.NewGuid().ToString("N") + "/test/room";
            string owner = "Blendity.PairOwner." + Hash128.Compute(pair);
            var approval = type.GetField("approved", stat);
            string prefs = System.Environment.GetEnvironmentVariable("BLENDITY_PREFS_DIR");
            var temp = System.IO.Directory.CreateDirectory(System.IO.Path.Combine(Application.temporaryCachePath,
                "pair-" + System.Guid.NewGuid().ToString("N")));
            bool priorHeld = LiveLinkClient.Held;
            var a = new LiveLinkApplier();
            void Pair() => type.GetMethod("MatchLocalProject", inst).Invoke(a, new object[] { 49172 });
            void Bind()
            {
                type.GetMethod("Hello", inst).Invoke(a, null);
                string peer = "'peer':'" + a.Peer + "','session':'sc','scene':'room'";
                void Send(string text) => Apply(a, text.Replace((char)39, '"'));
                Send("{'t':'ll125','v':1,'ready':true," + peer + "}");
                Send("{'t':'sync126','project':'" + pair.Split('/')[0] + "','branch':'test','mode':'protect'," + peer + "}");
            }
            void Reject()
            {
                LiveLinkClient.Held = false;
                var ex = Assert.Throws<System.Reflection.TargetInvocationException>(() => Pair());
                Assert.IsInstanceOf<System.FormatException>(ex.InnerException);
                Assert.IsTrue(LiveLinkClient.Held);
            }
            try
            {
                System.Environment.SetEnvironmentVariable("BLENDITY_PREFS_DIR", temp.FullName);
                string file = LiveLinkDiscovery.FilePath();
                string project = new System.IO.DirectoryInfo(Application.dataPath).Parent.FullName.Replace('\\','/');
                string json = "{\"protocol\":\"" + LiveLinkDiscovery.Protocol + "\",\"port\":49172,\"scene\":\"" +
                    testScene.name.Replace("\\", "\\\\").Replace("\"", "\\\"") + "\",\"pair126\":\"" + pair +
                    "\",\"unityProject\":\"" + project.Replace("\"", "\\\"") + "\"}";
                System.IO.File.WriteAllText(file, json);
                Assert.IsFalse(EditorPrefs.HasKey(key));
                Assert.IsFalse(EditorPrefs.HasKey(owner));
                Pair();
                Assert.IsFalse(EditorPrefs.HasKey(key));
                Assert.IsFalse(EditorPrefs.HasKey(owner));
                Bind();
                Assert.AreEqual(pair, EditorPrefs.GetString(key));
                Assert.AreEqual(key, EditorPrefs.GetString(owner));
                EditorPrefs.DeleteKey(key);
                EditorPrefs.DeleteKey(owner);
                a = new LiveLinkApplier();
                var legacy = new GameObject("Existing wall").AddComponent<BlendityLink>();
                string oldMesh = System.Guid.NewGuid().ToString("N");
                legacy.SetMeshAssetGuid(0, oldMesh);
                a.Objects.Add(31, legacy.gameObject);
                Reject();
                Assert.IsTrue(string.IsNullOrEmpty(legacy.ProjectScope));
                Assert.IsFalse(EditorPrefs.HasKey(key));
                approval.SetValue(null, key + ":" + pair);
                LiveLinkClient.Held = false;
                Pair();
                Assert.IsFalse(EditorPrefs.HasKey(key));
                Assert.IsTrue(string.IsNullOrEmpty(legacy.ProjectScope));
                Bind();
                string expected = key + "." + Hash128.Compute(pair) + ".";
                Assert.AreEqual(expected, legacy.ProjectScope);
                Assert.AreEqual(pair, EditorPrefs.GetString(key));
                Assert.AreEqual(key, EditorPrefs.GetString(owner));
                // Recreate the receiver. A remembered pair must not need another confirmation.
                a = new LiveLinkApplier();
                a.Objects[31] = legacy.gameObject;
                System.IO.File.WriteAllText(file, json.Replace(project, "renamed"));
                Pair();
                Bind();
                Assert.AreEqual(expected, legacy.ProjectScope);
                Assert.IsFalse(LiveLinkClient.Held);
                EditorPrefs.SetString(owner, "other-copy");
                Reject();
                Assert.AreEqual("other-copy", EditorPrefs.GetString(owner));
                Assert.AreEqual(expected, legacy.ProjectScope);
                legacy.ProjectScope = "other-scene";
                approval.SetValue(null, key + ":" + pair);
                Reject();
                Assert.AreEqual("other-scene", legacy.ProjectScope);
            }
            finally
            {
                approval.SetValue(null, null);
                foreach (var name in new[] { "pendingPair", "pendingKey", "pairProblem" })
                    type.GetField(name, stat)?.SetValue(null, null);
                EditorPrefs.DeleteKey(key);
                EditorPrefs.DeleteKey(owner);
                LiveLinkClient.Held = priorHeld;
                System.Environment.SetEnvironmentVariable("BLENDITY_PREFS_DIR", prefs);
                System.IO.File.Delete(System.IO.Path.Combine(temp.FullName, "livelink.json"));
                temp.Delete();
            }
        }

        [TestCase(1, 720000)]
        [TestCase(24, 30000)]
        public void ReferencePagesKeepEveryMeshBeyondEightMiB(int instances, int vertices)
        {
            var poll = new Dictionary<string, object> { ["request"] = "1", ["offset"] = 0d,
                ["packed127"] = 1d, ["peer"] = "unity", ["scene"] = "room", ["session"] = "first" };
            var sender = new ReferenceTransfer();
            var row = new NativeReferences.Row { @object = "wall", component = "renderer", asset = "mesh_cube",
                positions = new float[vertices * 3], triangles = new[] { 0, 1, vertices - 1 },
                world = new float[] {1,0,0,0, 0,1,0,0, 0,0,1,0, 2,3,4,1}, visible = true };
            row.positions[3] = 1;
            row.positions[vertices * 3 - 2] = 9.25f;
            int total = 1, captures = 0;
            void Capture(System.Action<NativeReferences.Row> emit)
            {
                ++captures;
                for (int i = 0; i < instances; ++i)
                {
                    row.@object = "wall" + i;
                    emit(row);
                }
            }
            using (var bytes = new System.IO.MemoryStream())
            {
                while (bytes.Length < total)
                {
                    var before = bytes.Length;
                    poll["offset"] = (double)before;
                    sender.Poll(poll, Capture, line =>
                    {
                        var j = (Dictionary<string, object>)MiniJson.Parse(line);
                        Assert.AreEqual((double)bytes.Length, j["offset"]);
                        total = (int)(double)j["total"];
                        var part = System.Convert.FromBase64String((string)j["data"]);
                        bytes.Write(part, 0, part.Length);
                        return true;
                    });
                    Assert.Greater(bytes.Length, before);
                    Assert.LessOrEqual(bytes.Length - before, 16 * 2048);
                }
                Assert.AreEqual(1, captures);
                Assert.Greater(total, 8 << 20);
                bytes.Position = 0;
                using (var r = new System.IO.BinaryReader(bytes))
                {
                    Assert.AreEqual(0x31465242, r.ReadInt32());
                    Assert.AreEqual(instances, r.ReadInt32());
                    Assert.AreEqual(0, r.ReadInt32());
                    Assert.AreEqual(0, r.ReadInt32());
                    Assert.AreEqual(0, r.ReadInt32());
                    for (int i = 0; i < instances; ++i)
                    {
                        int length = r.ReadInt32();
                        Assert.AreEqual(vertices * 3, r.ReadInt32());
                        Assert.AreEqual(3, r.ReadInt32());
                        string header = System.Text.Encoding.UTF8.GetString(r.ReadBytes(length));
                        Assert.AreEqual("wall" + i, JsonUtility.FromJson<NativeReferences.Row>(header).@object);
                        bytes.Position += (vertices * 3 - 2) * 4;
                        Assert.AreEqual(9.25f, r.ReadSingle());
                        bytes.Position += 12;
                        Assert.AreEqual(vertices - 1, r.ReadInt32());
                    }
                    Assert.AreEqual(total, bytes.Position);
                }
            }
        }

        static void CheckReferenceGrants(NativeReferences.Row wall)
        {
            var poll = new Dictionary<string, object> { ["request"] = "51", ["offset"] = 0d,
                ["peer"] = "unity", ["scene"] = "room", ["session"] = "first" };
            var sender = new ReferenceTransfer();
            var bytes = new List<byte>();
            int captures = 0, lines = 0, total = 0;
            string original = wall.prefab;
            wall.prefab = "壁/" + new string('x', 42000);
            string expected = JsonUtility.ToJson(wall);
            void Capture(System.Action<NativeReferences.Row> emit) { ++captures; emit(wall); }
            bool Send(string line)
            {
                ++lines;
                Assert.LessOrEqual(System.Text.Encoding.UTF8.GetByteCount(line) + 1, 4096);
                var j = (Dictionary<string, object>)MiniJson.Parse(line);
                Assert.AreEqual("referenceChunk127", j["t"]);
                Assert.AreEqual(poll["request"], j["request"]);
                Assert.AreEqual((double)bytes.Count, j["offset"]);
                total = (int)(double)j["total"];
                var slice = System.Convert.FromBase64String((string)j["data"]);
                Assert.AreEqual(System.Math.Min(2048, total - bytes.Count), slice.Length);
                bytes.AddRange(slice);
                return true;
            }
            sender.Poll(poll, Capture, Send);
            Assert.AreEqual(16, lines);
            Assert.AreEqual(32768, bytes.Count);
            wall.prefab = original;
            sender.Poll(poll, Capture, Send);
            poll["offset"] = 2048d;
            sender.Poll(poll, Capture, Send);
            Assert.AreEqual(16, lines);
            poll["offset"] = 32768d;
            sender.Poll(poll, Capture, Send);
            Assert.AreEqual(1, captures);
            Assert.AreEqual(total, bytes.Count);
            Assert.AreEqual("{\"complete\":false,\"rows\":[" + expected + "],\"deleted\":[]}",
                System.Text.Encoding.UTF8.GetString(bytes.ToArray()));
            bytes.Clear();
            poll["request"] = "52";
            poll["offset"] = 0d;
            sender.Poll(poll, Capture, Send);
            Assert.AreEqual(2, captures);
            Assert.Less(bytes.Count, 2048);
            sender.Clear();
            poll["offset"] = 32768d;
            sender.Poll(poll, Capture, Send);
            Assert.AreEqual(2, captures);
        }
        [Test]
        public void PlacedChairReferencesShareOneRootPerInstanceAndSkipLowerLODs()
        {
            manualMeshPath = AssetDatabase.GenerateUniqueAssetPath("Assets/ChairTriangle.asset");
            var triangle = new Mesh { vertices = new[] { Vector3.zero, Vector3.right, Vector3.up },
                                      triangles = new[] { 0, 1, 2 } };
            AssetDatabase.CreateAsset(triangle, manualMeshPath);
            string path = AssetDatabase.GenerateUniqueAssetPath("Assets/Chair.prefab");
            try
            {
                var template = new GameObject("Chair");
                Renderer Part(string name)
                {
                    var part = new GameObject(name);
                    part.transform.SetParent(template.transform, false);
                    part.AddComponent<MeshFilter>().sharedMesh = triangle;
                    return part.AddComponent<MeshRenderer>();
                }
                var group = template.AddComponent<LODGroup>();
                group.SetLODs(new[] { new LOD(0.5f, new[] { Part("Seat"), Part("Back") }),
                                      new LOD(0.1f, new[] { Part("Low") }) });
                var prefab = PrefabUtility.SaveAsPrefabAsset(template, path);
                Object.DestroyImmediate(template);
                foreach (float x in new[] { 3f, 8f })
                {
                    var instance = (GameObject)PrefabUtility.InstantiatePrefab(prefab, testScene);
                    instance.name = "Office Chair";
                    instance.transform.position = Vector3.right * x;
                }
                scenePath = AssetDatabase.GenerateUniqueAssetPath("Assets/ChairReferences.unity");
                Assert.IsTrue(EditorSceneManager.SaveScene(testScene, scenePath));
                var rows = new List<NativeReferences.Row>();
                var observed = new List<NativeReferences.Row>();
                Assert.IsTrue(NativeReferences.Capture(testScene, rows.Add, (go, row) => observed.Add(row)));
                Assert.AreEqual(4, rows.Count);
                Assert.AreEqual(2, observed.Count);
                Assert.AreEqual(2, rows.Sum(r => r.retired?.Length ?? 0));
                Assert.AreEqual(2, rows.Select(r => r.group).Distinct().Count());
                Assert.AreEqual(4, rows.Select(r => r.component).Distinct().Count());
                Assert.IsTrue(rows.All(r => r.name == "Office Chair" && r.groupCount == 2 &&
                    r.groupWorld[12] == r.world[12] && r.@object != r.group));
                CollectionAssert.AreEquivalent(observed.Select(r => r.@object), rows.Select(r => r.group).Distinct());
                var empty = new GameObject("Unused mesh slot");
                empty.transform.SetParent(testScene.GetRootGameObjects().First(g => g.name == "Office Chair").transform, false);
                empty.AddComponent<MeshFilter>();
                empty.AddComponent<MeshRenderer>();
                Assert.IsTrue(EditorSceneManager.SaveScene(testScene, scenePath));
                rows.Clear();
                Assert.IsFalse(NativeReferences.Capture(testScene, rows.Add));
                Assert.AreEqual(4, rows.Count);
                Assert.IsTrue(rows.All(r => r.groupCount == 2));
                var transient = Object.Instantiate(triangle);
                try
                {
                    empty.GetComponent<MeshFilter>().sharedMesh = transient;
                    rows.Clear();
                    Assert.IsFalse(NativeReferences.Capture(testScene, rows.Add));
                    Assert.AreEqual(4, rows.Count);
                    Assert.IsTrue(rows.All(r => r.groupCount == 2));
                }
                finally { Object.DestroyImmediate(transient); }
            }
            finally { AssetDatabase.DeleteAsset(path); }
        }

        [Test]
        public void SavedPrefabReferencesKeepPlacementAndExcludeLinkedChildren()
        {
            var rows = new List<NativeReferences.Row>();
            Assert.IsFalse(NativeReferences.Capture(testScene, rows.Add));
            manualMeshPath = AssetDatabase.GenerateUniqueAssetPath("Assets/ReferenceTriangle.asset");
            var triangle = new Mesh { vertices = new[] { Vector3.zero, Vector3.right, Vector3.up },
                                      triangles = new[] { 0, 1, 2 } };
            AssetDatabase.CreateAsset(triangle, manualMeshPath);
            string path = AssetDatabase.GenerateUniqueAssetPath("Assets/ReferenceWall.prefab");
            try
            {
                var template = new GameObject("Panel");
                template.AddComponent<MeshFilter>().sharedMesh = triangle;
                template.AddComponent<MeshRenderer>();
                template.AddComponent<BoxCollider>();
                var prefab = PrefabUtility.SaveAsPrefabAsset(template, path);
                Object.DestroyImmediate(template);
                var parent = new GameObject("Room").transform;
                parent.position = new Vector3(7, 8, 9);
                parent.localScale = new Vector3(-2, 1, 3);
                var first = (GameObject)PrefabUtility.InstantiatePrefab(prefab, testScene);
                first.transform.SetParent(parent, false);
                first.transform.localRotation = Quaternion.Euler(0, 30, 0);
                var second = (GameObject)PrefabUtility.InstantiatePrefab(prefab, testScene);
                second.SetActive(false);
                var generated = new GameObject("Linked");
                generated.AddComponent<BlendityLink>();
                var child = (GameObject)PrefabUtility.InstantiatePrefab(prefab, testScene);
                child.transform.SetParent(generated.transform);
                scenePath = AssetDatabase.GenerateUniqueAssetPath("Assets/NativeReferences.unity");
                Assert.IsTrue(EditorSceneManager.SaveScene(testScene, scenePath));
                Assert.IsTrue(NativeReferences.Capture(testScene, rows.Add));
                Assert.AreEqual(2, rows.Count);
                var wall = rows.Single(r => r.visible);
                var hidden = rows.Single(r => !r.visible);
                Assert.AreNotEqual(wall.@object, hidden.@object);
                Assert.AreNotEqual(wall.component, hidden.component);
                Assert.AreEqual(wall.asset, hidden.asset);
                Assert.AreEqual(path, wall.prefab);
                CollectionAssert.AreEqual(new[] { "Default" }, wall.layers);
                CollectionAssert.AreEqual(new[] { 0, 1, 2 }, wall.triangles);
                CollectionAssert.AreEqual(new float[] { 0,0,0, 1,0,0, 0,1,0 }, wall.positions);
                for (int i = 0; i < 16; ++i) Assert.AreEqual(first.transform.localToWorldMatrix[i], wall.world[i]);
                Assert.IsTrue(first.GetComponent<BoxCollider>());
                Assert.IsTrue(PrefabUtility.IsPartOfPrefabInstance(first));
                CheckReferenceGrants(wall);
                string json = JsonUtility.ToJson(wall);
                StringAssert.Contains("\"object\":", json);
                StringAssert.DoesNotContain("Collider", json);
                rows.Clear();
                first.transform.localPosition = Vector3.right;
                Assert.IsTrue(EditorSceneManager.SaveScene(testScene, scenePath));
                Assert.IsTrue(NativeReferences.Capture(testScene, rows.Add));
                Assert.AreEqual(wall.component, rows.Single(r => r.visible).component);
                Assert.AreEqual(5f, rows.Single(r => r.visible).world[12]);
                first.GetComponent<MeshFilter>().sharedMesh = null;
                Assert.IsTrue(EditorSceneManager.SaveScene(testScene, scenePath));
                rows.Clear();
                Assert.IsFalse(NativeReferences.Capture(testScene, rows.Add));
                Assert.AreEqual(hidden.component, rows.Single().component);
            }
            finally { AssetDatabase.DeleteAsset(path); }
        }

        [Test]
        public void SavingImmediatelyAfterPrefabDeletionRetiresOnlyThatInstanceOnce()
        {
            manualMeshPath = AssetDatabase.GenerateUniqueAssetPath("Assets/RemovalTriangle.asset");
            var mesh = new Mesh { vertices = new[] { Vector3.zero, Vector3.right, Vector3.up },
                                  triangles = new[] { 0, 1, 2 } };
            AssetDatabase.CreateAsset(mesh, manualMeshPath);
            string path = AssetDatabase.GenerateUniqueAssetPath("Assets/Removal.prefab");
            var type = typeof(NativeReferences).Assembly.GetType("Blendity.LiveLink.SavedReferences");
            try
            {
                var template = new GameObject("Billiards", typeof(MeshFilter), typeof(MeshRenderer));
                template.GetComponent<MeshFilter>().sharedMesh = mesh;
                var prefab = PrefabUtility.SaveAsPrefabAsset(template, path);
                Object.DestroyImmediate(template);
                GameObject Place() => (GameObject)PrefabUtility.InstantiatePrefab(prefab, testScene);
                var removed = Place();
                var duplicate = Place();
                var undo = Place();
                var filtered = Place();
                var moved = Place();
                var movedChild = new GameObject("Moved child", typeof(MeshFilter), typeof(MeshRenderer));
                movedChild.GetComponent<MeshFilter>().sharedMesh = mesh;
                var plain = new GameObject("Plain", typeof(MeshFilter), typeof(MeshRenderer));
                plain.GetComponent<MeshFilter>().sharedMesh = mesh;
                scenePath = AssetDatabase.GenerateUniqueAssetPath("Assets/Removal.unity");
                Assert.IsTrue(EditorSceneManager.SaveScene(testScene, scenePath));
                var cache = type.GetMethod("Prepare").Invoke(null, new object[] { testScene });
                type.GetMethod("Bind").Invoke(cache, new object[] { "project/main/test", "first", false });
                object Pending() => type.GetMethod("Pending").Invoke(cache, null);
                void Ack(object page) => type.GetMethod("Acknowledge").Invoke(cache, new[] { page });
                List<string> Removed(object page) => (List<string>)page.GetType().GetField("Removed").GetValue(page);
                string Id(GameObject go) => GlobalObjectId.GetGlobalObjectIdSlow(go).ToString();
                string target = Id(removed), survivor = Id(duplicate);
                Assert.AreNotEqual(target, survivor);
                var baseline = Pending();
                var rows = new List<NativeReferences.Row>();
                baseline.GetType().GetMethod("Emit").Invoke(baseline, new object[] {
                    new System.Action<NativeReferences.Row>(rows.Add), new System.Action(() => {}) });
                CollectionAssert.AreEquivalent(new[] { target, survivor, Id(undo), Id(filtered), Id(moved) },
                    rows.Where(row => row.group != null).Select(row => row.group));
                Assert.IsTrue(rows.Any(row => row.@object == Id(movedChild)));
                Ack(baseline);

                duplicate.GetComponent<MeshRenderer>().enabled = false;
                Object.DestroyImmediate(plain.GetComponent<MeshRenderer>());
                filtered.AddComponent<BlendityLink>();
                string undoId = Id(undo);
                Undo.IncrementCurrentGroup();
                Undo.DestroyObjectImmediate(undo);
                Undo.PerformUndo();
                Assert.IsTrue(GlobalObjectId.TryParse(undoId, out var restoredId));
                var restored = (GameObject)GlobalObjectId.GlobalObjectIdentifierToObjectSlow(restoredId);
                Assert.IsTrue(restored);
                restored.GetComponent<MeshFilter>().sharedMesh = null;

                Object.DestroyImmediate(removed);
                Assert.IsTrue(LiveLinkSceneSave.SaveAutomatically(testScene));
                Assert.IsEmpty(Removed(Pending()));
                Assert.IsTrue(EditorSceneManager.SaveScene(testScene));
                var sent = Pending();
                var tombstone = JsonUtility.FromJson<NativeReferences.Row>(Removed(sent).Single());
                Assert.AreEqual(target, tombstone.@object);
                Assert.AreEqual("instance1544", tombstone.component);
                Assert.AreEqual(target, tombstone.asset);
                Assert.AreEqual(survivor, Id(duplicate));
                Ack(sent);
                Assert.IsEmpty(Removed(Pending()));

                var other = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Additive);
                string otherPath = AssetDatabase.GenerateUniqueAssetPath("Assets/RemovalDestination.unity");
                try
                {
                    if (UnityEngine.SceneManagement.SceneManager.GetActiveScene() != other)
                        Assert.IsTrue(UnityEngine.SceneManagement.SceneManager.SetActiveScene(other));
                    Object.DestroyImmediate(duplicate);
                    Assert.IsTrue(EditorSceneManager.SaveScene(testScene));
                    Assert.IsEmpty(Removed(Pending()));
                    Assert.IsTrue(UnityEngine.SceneManagement.SceneManager.SetActiveScene(testScene));
                    Assert.IsTrue(EditorSceneManager.SaveScene(testScene));
                    var later = Pending();
                    Assert.AreEqual(survivor, JsonUtility.FromJson<NativeReferences.Row>(Removed(later).Single()).@object);
                    Ack(later);
                    Assert.IsEmpty(Removed(Pending()));

                    // The destination closes before the source gets another eligible save.
                    var parent = new GameObject("Moving hierarchy");
                    movedChild.transform.SetParent(parent.transform);
                    UnityEngine.SceneManagement.SceneManager.MoveGameObjectToScene(parent, other);
                    UnityEngine.SceneManagement.SceneManager.MoveGameObjectToScene(moved, other);
                    Assert.AreEqual(other, movedChild.scene);
                    Assert.IsTrue(EditorSceneManager.SaveScene(other, otherPath));
                }
                finally
                {
                    UnityEngine.SceneManagement.SceneManager.SetActiveScene(testScene);
                    Assert.IsTrue(EditorSceneManager.CloseScene(other, true));
                    AssetDatabase.DeleteAsset(otherPath);
                }
                Assert.IsTrue(moved == null && movedChild == null);
                Assert.IsTrue(EditorSceneManager.SaveScene(testScene));
                Assert.IsEmpty(Removed(Pending()));
            }
            finally
            {
                type.GetMethod("Close").Invoke(null, new object[] { testScene });
                AssetDatabase.DeleteAsset(path);
            }
        }

        [UnityTest]
        public IEnumerator ReloadKeepsAtlasAlignedWithBothUvChannels()
        {
            var a = Session();
            Apply(a, "{\"t\":\"object\",\"id\":42,\"kind\":\"mesh\",\"static\":true}");
            ApplyMesh(a, 42);
            var mesh = a.Objects[42].GetComponent<MeshFilter>().sharedMesh;
            var uv = mesh.vertices.Select(v => new Vector2(v.x * .5f, v.y)).ToArray();
            mesh.uv = uv;
            var guid = MeshGuid(mesh);
            AtlasPacket(a, 1, 2, true);
            Assert.IsEmpty(Diagnostic(a));
            var page = a.Objects[42].GetComponent<BlendityLink>().BakedPage;
            Assert.IsTrue(page);
            string pagePath = AssetDatabase.GetAssetPath(page);
            SaveAndReopen();
            yield return WaitForLightingPass();
            var go = new LiveLinkApplier().Objects[42];
            var restored = go.GetComponent<MeshFilter>().sharedMesh;
            Assert.AreEqual(guid, MeshGuid(restored));
            CollectionAssert.AreEqual(uv, restored.uv);
            var charts = restored.uv2;
            var vertices = restored.vertices;
            Assert.AreEqual(vertices.Length, charts.Length);
            foreach (int i in restored.triangles)
                Assert.AreEqual(new Vector2(.1f - vertices[i].x * .2f, .1f + vertices[i].y * .2f), charts[i]);
            var renderer = go.GetComponent<MeshRenderer>();
            Assert.AreEqual(new Vector4(1, 1, 0, 0), renderer.lightmapScaleOffset);
            AssertAtlasPage(AssetDatabase.LoadAssetAtPath<Texture2D>(pagePath), renderer, 2);
        }
    }
}
