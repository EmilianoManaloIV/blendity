// SPDX-License-Identifier: GPL-2.0-or-later
// Prepare a new fixture with bridges/unity/ManagedMeshCheck/prepare.py and set
// BLENDITY_MANAGED_MESH_PROOF to its absolute directory in a disposable batch project.
using System.Collections;
using System.IO;
using System.Linq;
using System.Net;
using System.Net.Sockets;
using System.Reflection;
using System.Text;
using UnityEditor.SceneManagement;
using UnityEngine.SceneManagement;
using NUnit.Framework;
using UnityEditor;
using UnityEngine;
using UnityEngine.TestTools;

namespace Blendity.LiveLink.Tests
{
    public partial class ReplayTests
    {
        static IEnumerator SendWalls(NetworkStream stream, string directory, string batch, int expected)
        {
            byte[] bytes = File.ReadAllBytes(Path.Combine(directory, batch + ".bin"));
            stream.Write(bytes, 0, bytes.Length);
            double deadline = EditorApplication.timeSinceStartup + 20;
            if (batch == "partial")
            {
                var parser = (LiveLinkStream)typeof(LiveLinkClient).GetField("stream",
                    BindingFlags.Static | BindingFlags.NonPublic).GetValue(null);
                while (LiveLinkClient.Connected && parser.PendingBytes < bytes.Length &&
                       EditorApplication.timeSinceStartup < deadline)
                    yield return null;
                Assert.AreEqual(bytes.Length, parser.PendingBytes, "Incomplete frame did not reach the receiver");
            }
            while (LiveLinkClient.Connected && LiveLinkClient.Messages < expected &&
                   EditorApplication.timeSinceStartup < deadline)
                yield return null;
            Assert.IsTrue(LiveLinkClient.Connected, batch + ": " + LiveLinkClient.Status);
            Assert.AreEqual(expected, LiveLinkClient.Messages, batch);
        }

        MeshFilter[] WallFilters()
        {
            var filters = testScene.GetRootGameObjects()
                .SelectMany(root => root.GetComponentsInChildren<MeshFilter>(true))
                .OrderBy(filter => filter.name).ToArray();
            Assert.AreEqual(6, filters.Length, "A replay must not duplicate a placement");
            for (int i = 0; i < filters.Length; i++)
            {
                Assert.AreEqual("Wall " + (i + 1), filters[i].name);
                Assert.AreEqual(1, filters[i].GetComponents<MeshRenderer>().Length);
                Assert.IsNotNull(filters[i].sharedMesh);
            }
            return filters;
        }

        sealed class WallState
        {
            readonly string guid;
            readonly Vector3[] vertices;
            readonly int[] triangles;
            readonly Vector3[] positions;
            readonly Quaternion[] rotations;
            readonly BoxCollider[] colliders;
            readonly string journal;
            readonly string[] priorAssets;

            public WallState(MeshFilter[] walls, string journal, string[] priorAssets)
            {
                this.journal = journal;
                this.priorAssets = priorAssets;
                Assert.IsFalse(priorAssets.Contains(MeshGuid(walls[0].sharedMesh)));
                Mesh source = walls[0].sharedMesh;
                guid = MeshGuid(source);
                vertices = source.vertices;
                triangles = source.triangles;
                Assert.AreEqual(8, vertices.Length);
                Assert.AreEqual(36, triangles.Length);
                Assert.AreEqual(3f, source.bounds.size.x, 0.0001f);
                positions = walls.Select(w => w.transform.localPosition).ToArray();
                rotations = walls.Select(w => w.transform.localRotation).ToArray();
                Assert.AreEqual(6, positions.Distinct().Count());
                colliders = new BoxCollider[6];
                for (int i = 0; i < walls.Length; i++)
                {
                    Assert.AreSame(source, walls[i].sharedMesh, walls[i].name);
                    colliders[i] = walls[i].gameObject.AddComponent<BoxCollider>();
                    colliders[i].size = new Vector3(3, 3, .2f);
                    colliders[i].center = Vector3.up * (i + 1) / 100;
                }
            }

            public void Check(MeshFilter[] walls, int width, bool reopened = false)
            {
                Mesh active = walls[0].sharedMesh;
                Assert.AreEqual(guid, MeshGuid(active));
                Assert.AreEqual(width, active.bounds.size.x, 0.0001f);
                CollectionAssert.AreEqual(triangles, active.triangles);
                var expected = vertices.Select(v => new Vector3(v.x * width / 3, v.y, v.z)).ToArray();
                CollectionAssert.AreEqual(expected, active.vertices);
                for (int i = 0; i < walls.Length; i++)
                {
                    var wall = walls[i];
                    Assert.AreEqual(i + 10, wall.GetComponent<BlendityLink>().Id, wall.name);
                    Assert.AreEqual(positions[i], wall.transform.localPosition, wall.name);
                    Assert.Less(Quaternion.Angle(rotations[i], wall.transform.localRotation), .1f, wall.name);
                    var collider = wall.GetComponents<BoxCollider>().Single();
                    if (!reopened) Assert.AreSame(colliders[i], collider, wall.name);
                    Assert.AreEqual(Vector3.up * (i + 1) / 100, collider.center, wall.name);
                    Assert.AreEqual(new Vector3(3, 3, .2f), collider.size, wall.name);
                    Mesh mesh = wall.sharedMesh;
                    if (i < 4)
                    {
                        Assert.AreSame(active, mesh, wall.name);
                        Assert.AreEqual(i + 10, wall.GetComponent<BlendityLink>().Id);
                        continue;
                    }
                    var link = wall.GetComponent<BlendityLink>();
                    Assert.IsTrue(link.MeshFrozen, wall.name);
                    Assert.AreEqual(i == 5, EditorPrefs.GetBool(journal + link.Id + ".unlink", false), wall.name);
                    Assert.AreNotSame(active, mesh, wall.name);
                    CollectionAssert.AreEqual(vertices, mesh.vertices, wall.name);
                    CollectionAssert.AreEqual(triangles, mesh.triangles, wall.name);
                }
                var current = AssetDatabase.FindAssets("t:Mesh", new[] { MeshFolder.TrimEnd('/') });
                CollectionAssert.AreEquivalent(priorAssets.Concat(new[] { guid }).ToArray(), current, "Expected a single generated wall asset");
                Assert.AreEqual(guid, EditorPrefs.GetString(journal + "nativeMeshes"), "Unexpected native mesh catalog");
                Debug.Log("Shared wall " + guid + " width " + width + " verified on six placements");
            }
        }

        static NetworkStream BeginWallSession(TcpClient socket, int pass, string pair)
        {
            socket.ReceiveTimeout = socket.SendTimeout = 3000;
            var stream = socket.GetStream();
            string hello = new StreamReader(stream).ReadLine();
            StringAssert.Contains("managed127=1", hello);
            StringAssert.Contains(pair, hello);
            string binding = "'peer':'" + LiveLinkClient.Applier.Peer +
                "','session':'proof" + pass + "','scene':'room'";
            string handshake = "{'t':'ll125','v':1,'ready':true," + binding + "}\n" +
                "{'t':'sync126','project':'proof','branch':'main','mode':'protect'," + binding + "}\n";
            byte[] bytes = Encoding.UTF8.GetBytes(handshake.Replace('\'', '"'));
            stream.Write(bytes, 0, bytes.Length);
            return stream;
        }

        // Exercise the same preview/final envelope as Link::Impl::pump_restore.
        // The first connection carrying a prepare ends before the final arrives.
        static IEnumerator HistoryWall(NetworkStream stream, string directory, int pass, string revision, string status)
        {
            var frame = File.ReadAllBytes(Path.Combine(directory, "first.bin"));
            int start = System.Array.IndexOf(frame, (byte)10) + 1;
            Assert.Greater(start, 0);
            string peer = LiveLinkClient.Applier.Peer;
            bool prepare = status == "prepared";
            string op = prepare ? "preview" : "final";
            string line = "{'t':'mesh','id':10,'history127':true,'guard127':true,'topology':" + revision + ",'verts':8," +
                (prepare ? "'prepare127':true," : "") +
                "'meshSource':'mesh_10','instanceMode':'follow','peer':'" + peer + "','session':'proof" + pass +
                "','revision126':{'type':'revision126','project':'proof','branch':'main','scene':'room'," +
                "'object':'10','component':'mesh','asset':'','op':'" + op + "','revision':'" + revision + "'},'bin':" +
                (frame.Length - start) + "}\n";
            byte[] header = Encoding.UTF8.GetBytes(line.Replace((char)39, '"'));
            stream.Write(header, 0, header.Length);
            stream.Write(frame, start, frame.Length - start);
            double deadline = EditorApplication.timeSinceStartup + 20;
            while (LiveLinkClient.Connected && !stream.DataAvailable && EditorApplication.timeSinceStartup < deadline)
                yield return null;
            Assert.IsTrue(stream.DataAvailable, LiveLinkClient.Status);
            using var reader = new StreamReader(stream, Encoding.UTF8, false, 1024, true);
            var ack = (System.Collections.Generic.Dictionary<string, object>)MiniJson.Parse(reader.ReadLine());
            Assert.AreEqual("ll125_ack", ack["t"]);
            Assert.AreEqual("history127", ack["feature"]);
            Assert.AreEqual(peer, ack["peer"]);
            Assert.AreEqual("room", ack["scene"]);
            Assert.AreEqual("proof" + pass, ack["session"]);
            Assert.AreEqual("10", ack["owner"]);
            Assert.AreEqual(revision, ack["revision"]);
            Assert.AreEqual(status, ack["status"]);
            Assert.AreEqual(prepare ? "prepare" : status == "rejected" ? "final" : "", ack["phase"]);
        }

        static IEnumerator EndWallSession(TcpClient socket, int pass)
        {
            // FIN lets the real client drain all queued bytes before detecting EOF.
            socket.Client.Shutdown(SocketShutdown.Send);
            double deadline = EditorApplication.timeSinceStartup + 20;
            while (LiveLinkClient.Connected && EditorApplication.timeSinceStartup < deadline)
                yield return null;
            Assert.IsFalse(LiveLinkClient.Connected, LiveLinkClient.Status);
            Assert.AreEqual(pass == 0 ? 20 : pass == 1 ? 17 : 22, LiveLinkClient.Messages);
        }

        [UnityTest, Timeout(240000)]
        public IEnumerator SharedWallSurvivesInterruptedTransfer()
        {
            string directory = System.Environment.GetEnvironmentVariable("BLENDITY_MANAGED_MESH_PROOF");
            Assert.IsNotEmpty(directory, "Requires the C5 managed mesh fixture");
            Assert.IsTrue(Application.isBatchMode && Path.IsPathRooted(directory));
            Assert.IsFalse(LiveLinkClient.Busy, "Use an isolated project with no active receiver");
            scenePath = AssetDatabase.GenerateUniqueAssetPath("Assets/ManagedWallProof.unity");
            Assert.IsTrue(EditorSceneManager.SaveScene(testScene, scenePath));
            var key = (string)typeof(LiveLinkApplier).GetMethod("SceneKey",
                BindingFlags.Static | BindingFlags.NonPublic).Invoke(null, null);
            Assert.IsNotEmpty(key);
            Assert.IsFalse(EditorPrefs.HasKey(key));
            const string pair = "proof/main/room";
            string journal = key + "." + Hash128.Compute(pair) + ".";
            bool held = LiveLinkClient.Held;
            var server = new TcpListener(IPAddress.Loopback, 0);
            server.Start();
            try
            {
                EditorPrefs.SetString(key, pair);
                // Other filtered replay cases can leave their own persistent mesh assets.
                string folder = MeshFolder.TrimEnd('/');
                var priorAssets = AssetDatabase.IsValidFolder(folder)
                    ? AssetDatabase.FindAssets("t:Mesh", new[] { folder }) : new string[0];
                WallState state = null;
                for (int pass = 0; pass < 3; pass++)
                {
                    Assert.IsTrue(LiveLinkClient.Connect(((IPEndPoint)server.LocalEndpoint).Port));
                    double deadline = EditorApplication.timeSinceStartup + 20;
                    while ((!server.Pending() || !LiveLinkClient.Connected) && EditorApplication.timeSinceStartup < deadline)
                        yield return null;
                    Assert.IsTrue(server.Pending() && LiveLinkClient.Connected, LiveLinkClient.Status);
                    using (var socket = server.AcceptTcpClient())
                    {
                        var stream = BeginWallSession(socket, pass, pair);
                        if (pass == 0)
                        {
                            yield return SendWalls(stream, directory, "initial", 16);
                            state = new WallState(WallFilters(), journal, priorAssets);
                            yield return SendWalls(stream, directory, "detach", 18);
                            state.Check(WallFilters(), 3);
                            yield return SendWalls(stream, directory, "first", 19);
                            state.Check(WallFilters(), 4);
                            yield return SendWalls(stream, directory, "second", 20);
                            state.Check(WallFilters(), 5);
                            yield return SendWalls(stream, directory, "partial", 20);
                            state.Check(WallFilters(), 5);
                        }
                        else
                        {
                            yield return SendWalls(stream, directory, "retry", 16);
                            state.Check(WallFilters(), 6);
                            Assert.IsFalse(EditorPrefs.HasKey(journal + "10.mesh"));
                            yield return HistoryWall(stream, directory, pass, "77", "prepared");
                            Assert.IsFalse(EditorPrefs.HasKey(journal + "10.mesh"));
                            state.Check(WallFilters(), 6);
                            if (pass == 2)
                            {
                                yield return HistoryWall(stream, directory, pass, "77", "applied");
                                Assert.AreEqual("77/final/mesh", EditorPrefs.GetString(journal + "10.mesh"));
                                state.Check(WallFilters(), 4);
                                yield return SendWalls(stream, directory, "final", 19);
                                state.Check(WallFilters(), 7);
                                yield return HistoryWall(stream, directory, pass, "78", "prepared");
                                Assert.AreEqual("77/final/mesh", EditorPrefs.GetString(journal + "10.mesh"));
                                // Losing the renderer after preparation is a definite refusal.
                                // Replacing it must not make a repeated final eligible again.
                                var wall = WallFilters()[0].gameObject;
                                var renderer = wall.GetComponent<MeshRenderer>();
                                var materials = renderer.sharedMaterials;
                                UnityEngine.Object.DestroyImmediate(renderer);
                                yield return HistoryWall(stream, directory, pass, "78", "rejected");
                                Assert.AreEqual("78/rejected/mesh", EditorPrefs.GetString(journal + "10.mesh"));
                                wall.AddComponent<MeshRenderer>().sharedMaterials = materials;
                                yield return HistoryWall(stream, directory, pass, "78", "rejected");
                                state.Check(WallFilters(), 7);
                            }
                        }
                        yield return EndWallSession(socket, pass);
                        state.Check(WallFilters(), 5 + pass);
                    }
                }
                Assert.IsTrue(EditorSceneManager.SaveScene(testScene, scenePath));
                Assert.IsTrue(EditorSceneManager.CloseScene(testScene, true));
                testScene = EditorSceneManager.OpenScene(scenePath, OpenSceneMode.Additive);
                if (SceneManager.GetActiveScene() != testScene)
                    Assert.IsTrue(SceneManager.SetActiveScene(testScene));
                state.Check(WallFilters(), 7, true);
            }
            finally
            {
                server.Stop();
                LiveLinkClient.Disconnect();
                LiveLinkClient.Held = held;
                foreach (string guid in EditorPrefs.GetString(journal + "nativeMeshes", "").Split(','))
                    if (guid.Length != 0) EditorPrefs.DeleteKey(journal + "mesh." + guid);
                EditorPrefs.DeleteKey(journal + "10.mesh");
                EditorPrefs.DeleteKey(journal + "10.max");
                EditorPrefs.DeleteKey(journal + "nativeMeshes");
                for (int id = 10; id <= 15; id++)
                {
                    EditorPrefs.DeleteKey(journal + id + ".created");
                    EditorPrefs.DeleteKey(journal + id + ".unlink");
                }
                EditorPrefs.DeleteKey(key);
            }
        }
    }
}
