// SPDX-License-Identifier: GPL-2.0-or-later
// Staged with the generated C5 prefab builder in the disposable L8 package.
using System.Linq;
using System.Collections;
using System.Collections.Generic;
using System.IO;
using System.Net;
using System.Net.Sockets;
using System.Reflection;
using System.Text;
using UnityEditor.SceneManagement;
using UnityEngine.TestTools;
using NUnit.Framework;
using UnityEditor;
using UnityEngine;

namespace Blendity.LiveLink.Tests
{
    public partial class ReplayTests
    {
        [UnityTest]
        public IEnumerator PairedPollReturnsOnlyNativeSceneGeometry()
        {
            Assert.IsFalse(LiveLinkClient.Busy);
            bool held = LiveLinkClient.Held;
            var triangle = new Mesh { vertices = new[] { Vector3.zero, Vector3.right, Vector3.up },
                                      triangles = new[] { 0, 1, 2 } };
            manualMeshPath = AssetDatabase.GenerateUniqueAssetPath("Assets/PollTriangle.asset");
            AssetDatabase.CreateAsset(triangle, manualMeshPath);
            var native = new GameObject("Native");
            native.AddComponent<MeshFilter>().sharedMesh = triangle;
            native.AddComponent<MeshRenderer>();
            native.AddComponent<BoxCollider>();
            native.transform.position = new Vector3(4, 5, 6);
            scenePath = AssetDatabase.GenerateUniqueAssetPath("Assets/ReferencePoll.unity");
            Assert.IsTrue(EditorSceneManager.SaveScene(testScene, scenePath));
            string key = (string)typeof(LiveLinkApplier).GetMethod("SceneKey",
                BindingFlags.Static | BindingFlags.NonPublic).Invoke(null, null);
            Assert.IsNotEmpty(key);
            Assert.IsFalse(EditorPrefs.HasKey(key));
            var server = new TcpListener(IPAddress.Loopback, 0);
            server.Start();
            try
            {
                const string pair = "proof/main/room";
                EditorPrefs.SetString(key, pair);
                for (int pass = 1; pass <= 2; ++pass)
                {
                    yield return PollOnce(server, pair, native, pass);
                    LiveLinkClient.Disconnect();
                    if (pass == 1) native.transform.position = new Vector3(8, 5, 6);
                }
            }
            finally
            {
                server.Stop();
                LiveLinkClient.Disconnect();
                LiveLinkClient.Held = held;
                EditorPrefs.DeleteKey(key);
            }
        }
        static IEnumerator PollOnce(TcpListener server, string pair, GameObject native, int pass)
        {
            Assert.IsTrue(LiveLinkClient.Connect(((IPEndPoint)server.LocalEndpoint).Port));
            double deadline = EditorApplication.timeSinceStartup + 20;
            while ((!server.Pending() || !LiveLinkClient.Connected) && EditorApplication.timeSinceStartup < deadline)
                yield return null;
            Assert.IsTrue(server.Pending() && LiveLinkClient.Connected, LiveLinkClient.Status);
            using var socket = server.AcceptTcpClient();
            var stream = BeginWallSession(socket, pass, pair);
            string poll = "{'t':'referencePoll127','project':'proof','branch':'main','scene':'room'," +
                "'peer':'" + LiveLinkClient.Applier.Peer + "','session':'proof" + pass + "','request':'88','offset':0}\n";
            var bytes = Encoding.UTF8.GetBytes((poll.Replace("proof" + pass, "other").Replace("88", "87") + poll)
                .Replace((char)39, '"'));
            stream.Write(bytes, 0, bytes.Length);
            while (!stream.DataAvailable && EditorApplication.timeSinceStartup < deadline) yield return null;
            Assert.IsTrue(stream.DataAvailable, LiveLinkClient.Status);
            string line = new StreamReader(stream).ReadLine();
            var reply = (Dictionary<string, object>)MiniJson.Parse(line);
            Assert.AreEqual("referenceChunk127", reply["t"]);
            Assert.AreEqual("88", reply["request"]);
            var raw = System.Convert.FromBase64String((string)reply["data"]);
            Assert.AreEqual((double)raw.Length, reply["total"]);
            var doc = (Dictionary<string, object>)MiniJson.Parse(Encoding.UTF8.GetString(raw));
            Assert.AreEqual(false, doc["complete"]);
            Assert.IsEmpty((List<object>)doc["deleted"]);
            var row = (Dictionary<string, object>)((List<object>)doc["rows"]).Single();
            Assert.AreEqual(pass == 1 ? 4d : 8d, ((List<object>)row["world"])[12]);
            Assert.AreEqual(9, ((List<object>)row["positions"]).Count);
            Assert.AreEqual(3, ((List<object>)row["triangles"]).Count);
            Assert.IsFalse(row.ContainsKey("components"));
            Assert.IsTrue(native.GetComponent<BoxCollider>());
            if (pass != 2) yield break;
            foreach (string request in new[] { "89", "90" })
            {
                if (request == "89") native.SetActive(false);
                else Undo.DestroyObjectImmediate(native);
                yield return null;
                yield return null;
                bytes = Encoding.UTF8.GetBytes(poll.Replace("88", request).Replace((char)39, '"'));
                stream.Write(bytes, 0, bytes.Length);
                while (!stream.DataAvailable && EditorApplication.timeSinceStartup < deadline) yield return null;
                Assert.IsTrue(stream.DataAvailable, LiveLinkClient.Status);
                reply = (Dictionary<string, object>)MiniJson.Parse(new StreamReader(stream).ReadLine());
                Assert.AreEqual(request, reply["request"]);
                raw = System.Convert.FromBase64String((string)reply["data"]);
                doc = (Dictionary<string, object>)MiniJson.Parse(Encoding.UTF8.GetString(raw));
                Assert.AreEqual(false, doc["complete"]);
                var deleted = (List<object>)doc["deleted"];
                if (request == "89") Assert.IsEmpty(deleted);
                else
                {
                    var target = (Dictionary<string, object>)deleted.Single();
                    foreach (string field in new[] { "object", "component", "asset" })
                        Assert.AreEqual(row[field], target[field]);
                }
            }
        }

        [Test]
        public void RoomEntryRemainsNestedAcrossReplayAndReload()
        {
            var entry = Room127Prefab.Create();
            var bell = entry.transform.Find("Bell");
            var mesh = bell.GetComponent<MeshFilter>().sharedMesh;
            var matrix = bell.localToWorldMatrix;
            var a = new LiveLinkApplier();
            MakeObject(a, 71, "Entry");
            ApplyMesh(a, 71);
            a = new LiveLinkApplier();
            Apply(a, "{\"t\":\"sync\",\"objects\":1}");
            MakeObject(a, 71, "Bell");
            Apply(a, "{\"t\":\"sync_end\"}");
            ApplyMesh(a, 71);
            SaveAndReopen();
            var restored = testScene.GetRootGameObjects().Single(go => go.name == "Entry");
            Assert.AreEqual("Assets/Room127/Entry.prefab", PrefabUtility.GetPrefabAssetPathOfNearestInstanceRoot(restored));
            var child = restored.transform.Find("Bell");
            Assert.IsTrue(child);
            Assert.AreEqual("Assets/Room127/Bell.prefab", PrefabUtility.GetPrefabAssetPathOfNearestInstanceRoot(child.gameObject));
            Assert.AreEqual(matrix, child.localToWorldMatrix);
            Assert.IsTrue(child.GetComponent<BoxCollider>());
            Assert.AreEqual(mesh, child.GetComponent<MeshFilter>().sharedMesh);
            Assert.IsEmpty(restored.GetComponentsInChildren<BlendityLink>(true));
        }
    }
}
