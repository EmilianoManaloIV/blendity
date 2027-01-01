// SPDX-License-Identifier: GPL-2.0-or-later
// EditMode test (Window > General > Test Runner): replays the recorded Live Link session in the Blendity repository
// (tests/fixtures/livelink_stream.bin; the package added from the repository's bridges/unity folder) through the
// applier and checks the scene it leaves. The session: Blendity's sample scene, a toon cube "Box", a rig of two bones;
// then the Box moved to (1, 2, 3), its material recoloured, one vertex moved, a bone turned 30 degrees, the Sphere
// deleted, Play and Stop.
using System.Collections;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using NUnit.Framework;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;

namespace Blendity.LiveLink.Tests
{
    public partial class ReplayTests
    {
        const string MeshFolder = "Assets/Blendity Live Link/Meshes/";
        string wavePath;
        Scene testScene;
        Scene originalScene;
        LightmapData[] originalMaps;
        LightmapsMode originalMode;
        string scenePath;
        string manualMeshPath;

        static string ProjectFile(string relativePath)
        {
            return Path.Combine(Application.dataPath, "..", relativePath);
        }

        static string FixturePath()
        {
            var pkg = UnityEditor.PackageManager.PackageInfo.FindForAssembly(typeof(LiveLinkApplier).Assembly);
            if (pkg == null)
                return "";
            return Path.GetFullPath(Path.Combine(pkg.resolvedPath, "..", "..", "..", "tests", "fixtures", "livelink_stream.bin"));
        }

        [SetUp]
        public void OpenScratchScene()
        {
            if (!File.Exists(ProjectFile(".blendity-smoke-project")))
                Assert.Ignore("Use a disposable Unity project marked with .blendity-smoke-project.");
            Assert.IsNull(GameObject.Find(LiveLinkApplier.RootName), "Start with no existing linked hierarchy.");
            originalScene = SceneManager.GetActiveScene();
            // The batch EditMode runner starts with an untitled default scene. Unity 2022
            // refuses additive scenes until it has a path. Never replace or close that scene.
            if (string.IsNullOrEmpty(originalScene.path))
            {
                Assert.IsTrue(Application.isBatchMode && SceneManager.sceneCount == 1 && !originalScene.isDirty,
                    "Replay needs a clean batch startup scene or an already saved scene.");
                string startup = AssetDatabase.GenerateUniqueAssetPath("Assets/BlendityReplayStartup.unity");
                Assert.IsTrue(EditorSceneManager.SaveScene(originalScene, startup));
            }
            // Atlas Undo can leave shared pages installed even after the additive
            // scratch scene closes and Unity restores the startup mode.
            originalMaps = LightmapSettings.lightmaps;
            originalMode = LightmapSettings.lightmapsMode;
            testScene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Additive);
            if (SceneManager.GetActiveScene() != testScene)
                SceneManager.SetActiveScene(testScene);
            Assert.AreEqual(testScene, SceneManager.GetActiveScene());
        }

        [TearDown]
        public void CloseScratchScene()
        {
            if (originalScene.IsValid() && originalScene.isLoaded)
                SceneManager.SetActiveScene(originalScene);
            if (testScene.IsValid() && testScene.isLoaded)
                EditorSceneManager.CloseScene(testScene, true);
            if (originalMaps != null)
            {
                LightmapSettings.lightmapsMode = originalMode;
                LightmapSettings.lightmaps = originalMaps;
                originalMaps = null;
            }
            if (!string.IsNullOrEmpty(scenePath))
                AssetDatabase.DeleteAsset(scenePath);
            if (!string.IsNullOrEmpty(manualMeshPath))
                AssetDatabase.DeleteAsset(manualMeshPath);
            if (wavePath != null && AssetDatabase.LoadAssetAtPath<AnimationClip>(wavePath) != null)
                AssetDatabase.DeleteAsset(wavePath);
            originalScene = default;
            testScene = default;
            scenePath = null;
            manualMeshPath = null;
            wavePath = null;
        }

        void SaveAndReopen()
        {
            scenePath = AssetDatabase.GenerateUniqueAssetPath("Assets/BlendityMeshReplay.unity");
            Assert.IsTrue(EditorSceneManager.SaveScene(testScene, scenePath));
            Assert.IsTrue(EditorSceneManager.CloseScene(testScene, true));
            testScene = EditorSceneManager.OpenScene(scenePath, OpenSceneMode.Additive);
            if (SceneManager.GetActiveScene() != testScene)
                SceneManager.SetActiveScene(testScene);
            Assert.AreEqual(testScene, SceneManager.GetActiveScene());
        }

        static string MeshGuid(Mesh mesh)
        {
            Assert.NotNull(mesh);
            Assert.IsTrue(EditorUtility.IsPersistent(mesh));
            var path = AssetDatabase.GetAssetPath(mesh);
            StringAssert.StartsWith(MeshFolder, path);
            StringAssert.EndsWith(".asset", path);
            Assert.AreEqual(mesh, AssetDatabase.LoadMainAssetAtPath(path));
            var guid = AssetDatabase.AssetPathToGUID(path);
            Assert.IsNotEmpty(guid);
            return guid;
        }

        static string[] LodMeshGuids(GameObject go)
        {
            return go.GetComponent<LODGroup>().GetLODs().Select(lod =>
                MeshGuid(lod.renderers[0].GetComponent<MeshFilter>().sharedMesh)).ToArray();
        }

        static LiveLinkMessage MeshFor(LiveLinkMessage source, long id)
        {
            var json = new Dictionary<string, object>(source.Json) { ["id"] = (double)id };
            return new LiveLinkMessage { Json = json, Bin = source.Bin };
        }

        static void Apply(LiveLinkApplier applier, string json, byte[] bytes = null)
        {
            var stream = new LiveLinkStream();
            var header = Encoding.UTF8.GetBytes(json + "\n");
            stream.Feed(header, header.Length);
            if (bytes != null)
                stream.Feed(bytes, bytes.Length);
            applier.Apply(stream.Next());
        }

        static void MakeObject(LiveLinkApplier applier, int id, string name)
        {
            Apply(applier, "{\"t\":\"object\",\"id\":" + id + ",\"name\":\"" + name +
                "\",\"kind\":\"mesh\",\"active\":true,\"materials\":[1,2]}");
        }

        [UnityTest]
        public IEnumerator RebindAfterInterruptedImportKeepsMeshComponentsAndLocalMaterials()
        {
            var server = new System.Net.Sockets.TcpListener(System.Net.IPAddress.Loopback, 0);
            server.Start();
            bool held = LiveLinkClient.Held;
            Material local = null;
            try
            {
                var port = ((System.Net.IPEndPoint)server.LocalEndpoint).Port;
                string guid = null, peer = null;
                for (int pass = 0; pass < 2; pass++)
                {
                    Assert.IsTrue(LiveLinkClient.Connect(port));
                    double deadline = EditorApplication.timeSinceStartup + 10;
                    while ((!server.Pending() || !LiveLinkClient.Connected) && EditorApplication.timeSinceStartup < deadline)
                        yield return null;
                    Assert.IsTrue(server.Pending() && LiveLinkClient.Connected, LiveLinkClient.Status);
                    using (var socket = server.AcceptTcpClient())
                    {
                        socket.ReceiveTimeout = 2000;
                        var stream = socket.GetStream();
                        var reader = new StreamReader(stream);
                        string hello = reader.ReadLine();
                        StringAssert.Contains("ack=1", hello);
                        StringAssert.Contains("lights=1", hello);
                        StringAssert.Contains("materials=1", hello);
                        StringAssert.Contains("edits=1", hello);
                        var a = LiveLinkClient.Applier;
                        Assert.IsFalse(a.Bound);
                        if (pass == 0) peer = a.Peer;
                        Assert.AreEqual(peer, a.Peer);
                        var data = TwoSubmeshes();
                        var writer = new BinaryWriter(stream);
                        writer.Write(Encoding.UTF8.GetBytes(
                            "{\"t\":\"material\",\"key\":1,\"name\":\"Office Ceiling\",\"gltf\":{\"pbrMetallicRoughness\":{\"roughnessFactor\":0.25}}}\n" +
                            "{\"t\":\"object\",\"id\":42,\"kind\":\"mesh\",\"materials\":[1,1]}\n" +
                            "{\"t\":\"mesh\",\"id\":42,\"verts\":6,\"bin\":" + data.Length + "}\n"));
                        writer.Write(data);
                        string binding = "\"peer\":\"" + peer + "\",\"scene\":\"room\",\"session\":\"s" + pass + "\"";
                        writer.Write(Encoding.UTF8.GetBytes("{\"t\":\"ll125\",\"v\":1,\"ready\":true," + binding + "}\n" +
                            "{\"t\":\"ll125_lights\",\"v\":1,\"feature\":\"lights\"," + binding +
                            ",\"owner\":\"42\",\"revision\":\"1\",\"body\":{\"type\":\"probe\",\"owner\":\"42\"," +
                            "\"revision\":\"1\",\"kind\":1,\"position\":[0,0,0],\"up\":[0,1,0],\"forward\":[0,0,1]," +
                            "\"center\":[0,0,0],\"size_m\":[3,3,3],\"mode\":1,\"resolution\":128,\"near_m\":0.1," +
                            "\"far_m\":100,\"projection\":true,\"hdr\":true,\"mask\":-1,\"blend_m\":0,\"intensity\":1,\"importance\":1}}\n" +
                            "{\"t\":\"ll125_materials\",\"v\":1,\"version\":1,\"feature\":\"materials\"," + binding +
                            ",\"owner\":\"42\",\"revision\":\"2\",\"key\":1,\"surface\":{\"version\":1}," +
                            "\"gltf\":{\"pbrMetallicRoughness\":{\"roughnessFactor\":0.125}}}\n" +
                            "{\"t\":\"ll125_materials\",\"v\":1,\"version\":1,\"feature\":\"materials\"," + binding +
                            ",\"owner\":\"42\",\"revision\":\"3\",\"key\":1,\"gltf\":false}\n" +
                            "{\"t\":\"ll125_edit_base\",\"feature\":\"edits\",\"v\":1,\"version\":1," + binding +
                            ",\"id\":\"42\",\"target\":\"v1/room/object/42/root\",\"field\":\"transform\"," +
                            "\"base\":\"2\",\"sequence\":\"1\"}\n"));
                        while (LiveLinkClient.Messages < 8 && LiveLinkClient.Connected && EditorApplication.timeSinceStartup < deadline)
                            yield return null;
                        Assert.AreEqual(8, LiveLinkClient.Messages, LiveLinkClient.Status);
                        for (int i = 1; i <= 3; i++)
                        {
                            var receipt = (Dictionary<string, object>)MiniJson.Parse(reader.ReadLine());
                            Assert.AreEqual("ll125_ack", receipt.GetString("t"));
                            Assert.AreEqual(i.ToString(), receipt.GetString("revision"));
                            Assert.AreEqual("s" + pass, receipt.GetString("session"));
                            Assert.AreEqual(i == 1 ? "lights" : "materials", receipt.GetString("feature"));
                            Assert.AreEqual(i == 3 || (pass == 1 && i == 2) ? "rejected" : "applied", receipt.GetString("status"));
                        }
                        Assert.AreEqual("s" + pass, a.Session);
                        var go = a.Objects[42];
                        var probe = go.GetComponent<ReflectionProbe>();
                        Assert.IsNotNull(probe, a.LightingNotice);
                        Assert.AreEqual(-1, probe.cullingMask);
                        var mesh = go.GetComponent<MeshFilter>().sharedMesh;
                        var renderer = go.GetComponent<MeshRenderer>();
                        var mats = renderer.sharedMaterials;
                        if (pass == 0)
                        {
                            guid = MeshGuid(mesh);
                            go.AddComponent<BoxCollider>().size = Vector3.one * 7;
                            Assert.AreSame(mats[0], mats[1]);
                            Bulk(a, "assets", 1, AssetBody(true), System.Array.Empty<byte>());
                            var firstReceipt = (Dictionary<string, object>)MiniJson.Parse(reader.ReadLine());
                            Assert.AreEqual("assets", firstReceipt.GetString("feature"));
                            Assert.AreEqual("applied", firstReceipt.GetString("status"), Diagnostic(a));
                            local = new Material(mats[0]);
                            mats[0] = local;
                            renderer.sharedMaterials = mats;
                        }
                        else
                        {
                            Assert.AreEqual(guid, MeshGuid(mesh));
                            Assert.AreEqual(Vector3.one * 7, go.GetComponent<BoxCollider>().size);
                            Assert.AreSame(local, mats[0]);
                        }
                        Assert.AreEqual("Office Ceiling", mats[1].name);
                        Assert.AreEqual(.875f, mats[1].GetFloat(a.Pipeline == "builtin" ? "_Glossiness" : "_Smoothness"), .001f);
                        if (pass == 0)
                        {
                            Bulk(a, "assets", 2, AssetBody(false), System.Array.Empty<byte>());
                            var applied = (Dictionary<string, object>)MiniJson.Parse(reader.ReadLine());
                            Assert.AreEqual("assets", applied.GetString("feature"));
                            // Slot zero was just replaced locally. The bridge must refuse the entire update.
                            Assert.AreEqual("rejected", applied.GetString("status"));
                            Assert.AreSame(local, renderer.sharedMaterials[0]);
                            Selection.activeGameObject = go;
                            go.transform.localPosition = Vector3.right * 3;
                            typeof(LiveLinkApplier).GetMethod("CaptureReturns",
                                System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic)
                                .Invoke(a, new object[] { true, false });
                            var proposal = (Dictionary<string, object>)MiniJson.Parse(reader.ReadLine());
                            Assert.AreEqual("ll125_proposal", proposal.GetString("t"));
                            Assert.AreEqual(1, proposal.GetNumber("version"));
                            Assert.AreEqual(peer, proposal.GetString("origin"));
                            var change = (Dictionary<string, object>)proposal.GetList("changes").Single();
                            Assert.AreEqual("[3,0,0,0,0,0,1,1,1,1]", change.GetString("value"));
                            writer.Write(Encoding.UTF8.GetBytes("{\"t\":\"ll125_ack\",\"feature\":\"edits\"," +
                                "\"v\":1,\"version\":1,\"kind\":\"ack\",\"status\":\"applied\",\"sequence\":\"1\"," +
                                "\"project\":\"room\",\"origin\":\"" + peer + "\",\"revision\":\"3\"," + binding + "}\n"));
                            while (LiveLinkClient.Messages < 9 && EditorApplication.timeSinceStartup < deadline)
                                yield return null;
                            Assert.IsEmpty(SessionState.GetString("Blendity.1097.room", ""));
                        }
                        writer.Write(Encoding.UTF8.GetBytes("{\"t\":\"mesh\",\"id\":42,\"bin\":512}\npartial"));
                        yield return null;
                        yield return null;
                        Assert.AreEqual(pass == 0 ? 9 : 8, LiveLinkClient.Messages);
                        LiveLinkClient.Hold();
                        Assert.IsFalse(a.Bound);
                    }
                }
            }
            finally
            {
                LiveLinkClient.Disconnect();
                LiveLinkClient.Held = held;
                SessionState.EraseString("Blendity.1097.room");
                server.Stop();
                if (local) Object.DestroyImmediate(local);
            }
        }

        [Test]
        public void EnvironmentEditsValidateBeforeWritingAndRestoreTheLocalLook()
        {
            var a = Session();
            string Frame(string revision, string body, string owner = "0") =>
                ("{'t':'ll125_lights','feature':'lights','v':1,'version':1,'scene':'room','session':'s','peer':'" +
                a.Peer + "','owner':'" + owner + "','revision':'" + revision + "','body':{'type':'environment'," +
                "'hdri_asset':'0','reflection_intensity':0.4,'strength':0.5," + body + "}}").Replace('\'','"');
            const string gradient = "'mode':0,'sky':[1,0,0],'equator':[0,1,0],'ground':[0,0,1]";
            const string flat = "'mode':3,'color':[0,1,0]";
            RenderSettings.fog = true;
            RenderSettings.ambientMode = UnityEngine.Rendering.AmbientMode.Flat;
            RenderSettings.ambientLight = Color.yellow;
            Apply(a, Frame("1", gradient));
            Assert.AreEqual(UnityEngine.Rendering.AmbientMode.Trilight, RenderSettings.ambientMode);
            Assert.IsTrue(RenderSettings.ambientSkyColor == new Color(.5f,0,0).gamma);
            Assert.AreEqual(.4f, RenderSettings.reflectionIntensity, .001f);
            Assert.IsTrue(RenderSettings.fog);
            Apply(a, ("{'t':'ll125','v':1,'ready':true,'peer':'" + a.Peer +
                "','scene':'room','session':'s'}").Replace('\'','"'));
            Apply(a, Frame("1", flat));
            Apply(a, Frame("2", flat, "42"));
            Apply(a, Frame("2", "'mode':0,'sky':[1,1,1],'equator':[0],'ground':[1,1,1]"));
            Assert.AreEqual(UnityEngine.Rendering.AmbientMode.Trilight, RenderSettings.ambientMode);
            Assert.IsTrue(RenderSettings.ambientSkyColor == new Color(.5f,0,0).gamma);
            Apply(a, Frame("2", flat).Replace("0.4", "2.0"));
            Assert.AreEqual(2f, RenderSettings.reflectionIntensity, .001f);
            Assert.AreEqual(UnityEngine.Rendering.AmbientMode.Flat, RenderSettings.ambientMode);
            Assert.IsTrue(RenderSettings.ambientLight == new Color(0,.5f,0).gamma);
            RenderSettings.ambientLight = Color.magenta;
            Apply(a, "{\"t\":\"world\",\"mode\":\"gradient\",\"fog\":{\"enabled\":false}}");
            Assert.IsFalse(RenderSettings.fog);
            Apply(a, Frame("3", gradient));
            Assert.AreEqual(Color.magenta, RenderSettings.ambientLight);
            var look = GameObject.Find(LiveLinkApplier.LookName).GetComponent<BlendityLook>();
            look.RestoreSceneLighting();
            Assert.AreEqual(Color.yellow, RenderSettings.ambientLight);
            Assert.IsTrue(RenderSettings.fog);
            Apply(a, Frame("4", gradient));
            Assert.AreEqual(Color.yellow, RenderSettings.ambientLight);
        }

        [UnityTest]
        public IEnumerator CapturedEnvironmentReceiptsReflectNativeApplication()
        {
            string folder = System.Environment.GetEnvironmentVariable("BLENDITY_ENVIRONMENT_REPLAY");
            if (string.IsNullOrEmpty(folder)) Assert.Ignore("Supply extracted driver captures from environments.py.");
            string[] paths = Directory.GetFiles(folder, "*.wire");
            Assert.AreEqual(10, paths.Length);
            const string peerKey = "Blendity.LiveLink.Peer";
            string saved = SessionState.GetString(peerKey, "");
            bool held = LiveLinkClient.Held;
            var server = new System.Net.Sockets.TcpListener(System.Net.IPAddress.Loopback, 0);
            server.Start();
            try
            {
                foreach (string path in paths)
                {
                    string[] lines = File.ReadAllLines(path);
                    var frame = (Dictionary<string, object>)MiniJson.Parse(lines[2]);
                    SessionState.SetString(peerKey, frame.GetString("peer"));
                    Assert.IsTrue(LiveLinkClient.Connect(((System.Net.IPEndPoint)server.LocalEndpoint).Port));
                    double deadline = EditorApplication.timeSinceStartup + 10;
                    while ((!server.Pending() || !LiveLinkClient.Connected) && EditorApplication.timeSinceStartup < deadline)
                        yield return null;
                    Assert.IsTrue(LiveLinkClient.Connected && server.Pending(), LiveLinkClient.Status);
                    using (var socket = server.AcceptTcpClient())
                    {
                        socket.ReceiveTimeout = 2000;
                        var stream = socket.GetStream();
                        var reader = new StreamReader(stream);
                        StringAssert.Contains(frame.GetString("peer"), reader.ReadLine());
                        byte[] bytes = File.ReadAllBytes(path);
                        stream.Write(bytes, 0, bytes.Length);
                        while (LiveLinkClient.Messages < 3 && EditorApplication.timeSinceStartup < deadline)
                            yield return null;
                        Assert.AreEqual(3, LiveLinkClient.Messages, LiveLinkClient.Status);
                        string line = reader.ReadLine();
                        var receipt = (Dictionary<string, object>)MiniJson.Parse(line);
                        Assert.AreEqual("ll125_ack", receipt.GetString("t"));
                        foreach (string key in new[] { "peer", "scene", "session", "owner", "revision", "feature" })
                            Assert.AreEqual(frame.GetString(key), receipt.GetString(key));
                        Assert.AreEqual("applied", receipt.GetString("status"), LiveLinkClient.Applier.LightingNotice);
                        Assert.AreEqual(UnityEngine.Rendering.AmbientMode.Trilight, RenderSettings.ambientMode);
                        Assert.IsTrue(RenderSettings.ambientSkyColor == new Color(.45f,.52f,.62f).gamma);
                        Assert.IsTrue(RenderSettings.ambientEquatorColor == new Color(.32f,.34f,.36f).gamma);
                        Assert.IsTrue(RenderSettings.ambientGroundColor == new Color(.16f,.15f,.14f).gamma);
                        Assert.AreEqual(1f, RenderSettings.reflectionIntensity);
                        Debug.Log("Environment replay " + Path.GetFileName(path) + " " + line);
                        // An unsupported HDRI must get a rejection, as must a replayed revision.
                        StringAssert.Contains("\"mode\":0", lines[2]);
                        StringAssert.Contains("\"revision\":\"1\"", lines[2]);
                        bytes = Encoding.UTF8.GetBytes(lines[2].Replace("\"mode\":0", "\"mode\":2")
                            .Replace("\"revision\":\"1\"", "\"revision\":\"2\"") + "\n" + lines[2] + "\n");
                        stream.Write(bytes, 0, bytes.Length);
                        while (LiveLinkClient.Messages < 5 && EditorApplication.timeSinceStartup < deadline)
                            yield return null;
                        for (int i = 0; i < 2; i++)
                            Assert.AreEqual("rejected", ((Dictionary<string, object>)MiniJson.Parse(reader.ReadLine())).GetString("status"));
                        Assert.AreEqual(UnityEngine.Rendering.AmbientMode.Trilight, RenderSettings.ambientMode);
                        LiveLinkClient.Hold();
                    }
                }
            }
            finally
            {
                LiveLinkClient.Disconnect();
                LiveLinkClient.Held = held;
                SessionState.SetString(peerKey, saved);
                server.Stop();
            }
        }

        [Test]
        public void ReconnectPreservesBothUvChannelsMeshColliderAndLocalComponents()
        {
            var a = new LiveLinkApplier();
            MakeObject(a, 71, "Wall");
            MakeObject(a, 72, "Wall");
            ApplyMesh(a, 71);
            var go = a.Objects[71];
            var local = go.AddComponent<AudioSource>();
            var guid = MeshGuid(go.GetComponent<MeshFilter>().sharedMesh);
            var sibling = a.Objects[72];
            a = new LiveLinkApplier();
            Apply(a, "{\"t\":\"sync\",\"objects\":1}");
            Apply(a, "{\"t\":\"material\",\"key\":1,\"name\":\"Brick\",\"gltf\":{}}");
            Apply(a, "{\"t\":\"material\",\"key\":2,\"name\":\"Plaster\",\"gltf\":{}}");
            MakeObject(a, 71, "Exterior");
            Apply(a, "{\"t\":\"collider\",\"id\":71,\"shape\":\"mesh\"}");
            Apply(a, "{\"t\":\"sync_end\"}");
            var bytes = TwoSubmeshes(true);
            Apply(a, "{\"t\":\"mesh\",\"id\":71,\"verts\":6,\"bin\":" + bytes.Length + "}", bytes);
            Assert.IsTrue(sibling == null);
            Assert.AreSame(go, a.Objects[71]);
            Assert.AreSame(local, go.GetComponent<AudioSource>());
            var mesh = go.GetComponent<MeshFilter>().sharedMesh;
            Assert.AreEqual(guid, MeshGuid(mesh));
            Assert.AreSame(mesh, go.GetComponentInChildren<MeshCollider>().sharedMesh);
            Assert.AreEqual(2, mesh.subMeshCount);
            Assert.AreEqual(6, mesh.uv2.Length);
            Assert.AreEqual(new Vector2(0, 1), mesh.uv[3]);
            Assert.AreEqual(new Vector2(.25f, .5f), mesh.uv2[3]);
            var slots = go.GetComponent<MeshRenderer>().sharedMaterials;
            Assert.AreEqual(2, slots.Length);
            Assert.IsTrue(slots[0] && slots[1] && slots[0] != slots[1]);
        }

        [Test]
        public void CopiedLinksCannotCompeteForAnIdOrMeshOnReconnect()
        {
            var a = new LiveLinkApplier();
            MakeObject(a, 71, "Panel");
            ApplyMesh(a, 71);
            var go = a.Objects[71];
            var copy = Object.Instantiate(go, go.transform.parent);
            copy.SetActive(false);
            Assert.Throws<System.InvalidOperationException>(() => new LiveLinkApplier());
            copy.GetComponent<BlendityLink>().Id = 72;
            Assert.Throws<System.InvalidOperationException>(() => new LiveLinkApplier());
            Assert.AreSame(go.GetComponent<MeshFilter>().sharedMesh, copy.GetComponent<MeshFilter>().sharedMesh);
            Object.DestroyImmediate(copy);
            Assert.AreSame(go, new LiveLinkApplier().Objects[71]);
        }

        [Test]
        public void PartialSyncAndInvalidDeletesKeepTheLastColliderAndItsOwner()
        {
            var a = new LiveLinkApplier();
            MakeObject(a, 71, "Panel");
            Apply(a, "{\"t\":\"collider\",\"id\":71,\"shape\":\"box\",\"center\":[0,0,0],\"size\":[1,1,1]}");
            var go = a.Objects[71];
            var box = go.GetComponentInChildren<BoxCollider>();
            Assert.IsTrue(box);
            Apply(a, "{\"t\":\"sync\",\"objects\":2}");
            MakeObject(a, 71, "Panel");
            Assert.Throws<System.FormatException>(() => MakeObject(a, 71, "Duplicate"));
            Assert.AreEqual("Panel", go.name);
            Assert.Throws<System.FormatException>(() => Apply(a, "{\"t\":\"sync_end\"}"));
            Assert.IsTrue(box);
            a = new LiveLinkApplier();
            Assert.Throws<System.FormatException>(() => Apply(a, "{\"t\":\"delete\",\"id\":71.5}"));
            go.GetComponent<BlendityLink>().Id = 72;
            Assert.Throws<System.InvalidOperationException>(() => Apply(a, "{\"t\":\"delete\",\"id\":71}"));
            Assert.IsTrue(go && box);
            a = new LiveLinkApplier();
            Apply(a, "{\"t\":\"sync\",\"objects\":1}");
            MakeObject(a, 72, "Panel");
            Apply(a, "{\"t\":\"sync_end\"}");
            Assert.IsTrue(go && box == null);
        }

        [Test]
        public void LegacySyncChecksAllOwnersBeforePruningAnySibling()
        {
            var a = new LiveLinkApplier();
            MakeObject(a, 71, "Wall");
            MakeObject(a, 72, "Stairs");
            var wall = a.Objects[71];
            var stairs = a.Objects[72];
            Apply(a, "{\"t\":\"sync\"}");
            MakeObject(a, 71, "Wall");
            wall.GetComponent<BlendityLink>().Id = 73;
            Assert.Throws<System.InvalidOperationException>(() => Apply(a, "{\"t\":\"sync_end\"}"));
            Assert.IsTrue(wall && stairs);
            wall.GetComponent<BlendityLink>().Id = 71;
            a = new LiveLinkApplier();
            Apply(a, "{\"t\":\"sync\"}");
            MakeObject(a, 71, "Wall");
            Apply(a, "{\"t\":\"sync_end\"}");
            Assert.IsTrue(wall && stairs == null);
        }

        static byte[] TwoSubmeshes(bool charts = false)
        {
            int size = charts ? 132 : 84;
            string view = charts ? @",{""buffer"":0,""byteOffset"":84,""byteLength"":48}" : "";
            string channels = charts ? @",
                {""bufferView"":3,""componentType"":5126,""count"":3,""type"":""VEC2""},
                {""bufferView"":3,""byteOffset"":24,""componentType"":5126,""count"":3,""type"":""VEC2""}" : "";
            string uv = charts ? @",""TEXCOORD_0"":4,""TEXCOORD_1"":5" : "";
            string document = @"{""asset"":{""version"":""2.0""},""buffers"":[{""byteLength"":" + size + @"}],
                ""bufferViews"":[{""buffer"":0,""byteOffset"":0,""byteLength"":72},
                                  {""buffer"":0,""byteOffset"":72,""byteLength"":6},
                                  {""buffer"":0,""byteOffset"":78,""byteLength"":6}" + view + @"],
                ""accessors"":[{""bufferView"":0,""componentType"":5126,""count"":3,""type"":""VEC3""},
                               {""bufferView"":0,""byteOffset"":36,""componentType"":5126,""count"":3,""type"":""VEC3""},
                               {""bufferView"":1,""componentType"":5123,""count"":3,""type"":""SCALAR""},
                               {""bufferView"":2,""componentType"":5123,""count"":3,""type"":""SCALAR""}" + channels + @"],
                ""meshes"":[{""primitives"":[{""attributes"":{""POSITION"":0" + uv + @"},""indices"":2,""extras"":{""slot"":0}},
                                           {""attributes"":{""POSITION"":1" + uv + @"},""indices"":3,""extras"":{""slot"":1}}]}]}";
            var json = Encoding.UTF8.GetBytes(document.PadRight((document.Length + 3) & ~3));
            using (var stream = new MemoryStream())
            using (var writer = new BinaryWriter(stream))
            {
                writer.Write(0x46546C67u);
                writer.Write(2u);
                writer.Write(28 + json.Length + size);
                writer.Write(json.Length);
                writer.Write(0x4E4F534Au);
                writer.Write(json);
                writer.Write(size);
                writer.Write(0x004E4942u);
                foreach (var p in new float[] { 0, 0, 0, 1, 0, 0, 0, 1, 0, 2, 0, 0, 3, 0, 0, 2, 1, 0 })
                    writer.Write(p);
                foreach (var i in new ushort[] { 0, 1, 2, 0, 1, 2 })
                    writer.Write(i);
                if (charts)
                    foreach (var v in new float[] { 0, 0, 1, 0, 0, 1, .25f, .5f, .75f, .5f, .25f, .75f })
                        writer.Write(v);
                return stream.ToArray();
            }
        }

        [UnityTest]
        public IEnumerator PendingLightmapKeepsInstalledHdrPageUntilItsMatchingMeshArrives()
        {
            yield return ReplayPendingLightmap(false);
        }

        [UnityTest]
        public IEnumerator ImportedColorPagePreservesLocalDirectionalLighting()
        {
            yield return ReplayPendingLightmap(true);
        }

        static IEnumerator WaitForLightingPass()
        {
            var queued = typeof(LiveLinkApplier).GetField("lightingQueued",
                System.Reflection.BindingFlags.Static | System.Reflection.BindingFlags.NonPublic);
            Assert.NotNull(queued);
            Assert.IsTrue((bool)queued.GetValue(null), "Expected deferred lightmap work");
            return WaitForLightingIdle(queued);
        }

        static IEnumerator WaitForLightingIdle(System.Reflection.FieldInfo queued)
        {
            double deadline = EditorApplication.timeSinceStartup + 10;
            while ((bool)queued.GetValue(null) && EditorApplication.timeSinceStartup < deadline)
                yield return null;
            Assert.IsFalse((bool)queued.GetValue(null), "Lightmap work did not settle");
        }

        IEnumerator ReplayPendingLightmap(bool directional)
        {
            if (NativeBake.ImportIssue(UnityEngine.Rendering.GraphicsSettings.currentRenderPipeline ?
                UnityEngine.Rendering.GraphicsSettings.currentRenderPipeline.GetType().Name : "", false, false, false) != null)
                Assert.Ignore("Color page import is not supported in this pipeline.");
            var a = new LiveLinkApplier();
            MakeObject(a, 17, "Ceiling");
            ApplyMesh(a, 17);
            var link = a.Objects[17].GetComponent<BlendityLink>();
            var renderer = link.GetComponent<MeshRenderer>();
            var pixels = new byte[12];
            System.Buffer.BlockCopy(new float[] { 8, 2, .5f }, 0, pixels, 0, 12);
            const string page = "{\"t\":\"lightmap\",\"page\":\"3\",\"width\":1,\"height\":1,\"bin\":12}";
            const string bind = "{\"t\":\"lightmapbind\",\"id\":17,\"page\":\"3\",\"binding\":\"7\"}";
            var chart = TwoSubmeshes(true);
            string mesh = "{\"t\":\"mesh\",\"id\":17,\"verts\":6,\"lightmap\":\"3\",\"binding\":\"7\",\"bin\":" + chart.Length + "}";
            if (directional)
            {
                // Queue activation explicitly even if setup ran on a previous editor tick.
                Assert.IsTrue(SceneManager.SetActiveScene(originalScene));
                Assert.IsTrue(SceneManager.SetActiveScene(testScene));
                LightmapSettings.lightmapsMode = LightmapsMode.CombinedDirectional;
                LightmapSettings.lightmaps = new[] { new LightmapData {
                    lightmapColor = Texture2D.whiteTexture, lightmapDir = Texture2D.grayTexture
                } };
                LogAssert.Expect(LogType.Warning, new System.Text.RegularExpressions.Regex(
                    "^Live Link kept Unity's directional lighting"));
            }
            Apply(a, page, pixels);
            Apply(a, bind);
            Apply(a, mesh, chart);
            if (directional)
            {
                yield return WaitForLightingPass();
                Assert.IsFalse(link.BakedPage);
                Assert.AreEqual(LightmapsMode.CombinedDirectional, LightmapSettings.lightmapsMode);
                var local = LightmapSettings.lightmaps;
                Assert.AreEqual(1, local.Length);
                Assert.AreSame(Texture2D.whiteTexture, local[0].lightmapColor);
                Assert.AreSame(Texture2D.grayTexture, local[0].lightmapDir);
                yield break;
            }
            var original = link.BakedPage;
            Assert.IsTrue(original);
            Assert.AreEqual(8f, original.GetPixel(0, 0).r);
            string path = AssetDatabase.GetAssetPath(original);
            StringAssert.StartsWith("Assets/Blendity Live Link/Lightmaps/", path);
            string guid = AssetDatabase.AssetPathToGUID(path);
            Assert.IsNotEmpty(guid);
            SaveAndReopen();
            yield return WaitForLightingPass();
            a = new LiveLinkApplier();
            link = a.Objects[17].GetComponent<BlendityLink>();
            renderer = link.GetComponent<MeshRenderer>();
            original = link.BakedPage;
            Assert.AreEqual(guid, AssetDatabase.AssetPathToGUID(AssetDatabase.GetAssetPath(original)));
            int slot = renderer.lightmapIndex;
            Assert.That(slot, Is.InRange(0, LightmapSettings.lightmaps.Length - 1),
                $"Restored slot {slot}, count {LightmapSettings.lightmaps.Length}, mode {LightmapSettings.lightmapsMode}");
            Assert.AreSame(original, LightmapSettings.lightmaps[slot].lightmapColor);
            Assert.AreEqual(LightmapsMode.NonDirectional, LightmapSettings.lightmapsMode);
            Apply(a, page, pixels);
            Apply(a, bind.Replace("\"3\"", "\"9\""));
            Assert.AreSame(original, link.BakedPage);
            Apply(a, bind);
            Apply(a, mesh.Replace("\"7\"", "\"6\""), chart);
            Assert.AreEqual(slot, renderer.lightmapIndex);
            Assert.AreSame(original, link.BakedPage);
            Apply(a, mesh, chart);
            Assert.AreEqual(guid, AssetDatabase.AssetPathToGUID(AssetDatabase.GetAssetPath(link.BakedPage)));
            Apply(a, bind);
            Apply(a, "{\"t\":\"lightmapdrop\",\"page\":\"3\"}");
            Apply(a, page, pixels);
            // A retired binding must be rejected before even attempting GLB decode.
            Apply(a, mesh, new byte[chart.Length]);
            Apply(a, bind);
            Assert.Throws<System.FormatException>(() => Apply(a, page.Replace("\"width\":1", "\"width\":2"), pixels));
            Apply(a, mesh, new byte[chart.Length]);
            Assert.AreSame(original, link.BakedPage);
            Apply(a, "{\"t\":\"lightmapbind\",\"id\":17,\"page\":\"\"}");
            Assert.IsFalse(link.BakedPage);
            Apply(a, mesh, chart);
            Assert.IsFalse(link.BakedPage);
            yield return WaitForLightingPass();
            Assert.IsTrue(renderer.lightmapIndex == -1 || renderer.lightmapIndex == 0xffff);
            if (originalMaps.Length == 0)
                Assert.IsEmpty(LightmapSettings.lightmaps, "Unused bridge page remained after detach");
        }

        [Test]
        public void UnavailableVolumePackageLeavesTheObjectAlone()
        {
            // The disposable project lacks the package. In a world project the
            // same incomplete frame must leave the native components alone too.
            var volume = LiveLinkApplier.FindType(LiveLinkApplier.LightVolumeType);
            var a = new LiveLinkApplier();
            MakeObject(a, 17, "Hall");
            var owner = a.Objects[17];
            var before = owner.GetComponents<Component>();
            Apply(a, "{\"t\":\"lightvolume\",\"id\":17}");
            CollectionAssert.AreEqual(before, owner.GetComponents<Component>());
            if (volume == null)
            {
                StringAssert.Contains("3.0.1", a.LightingNotice);
                StringAssert.Contains("is missing", a.LightingNotice);
            }
            else
            {
                var package = UnityEditor.PackageManager.PackageInfo.FindForAssembly(volume.Assembly);
                if (package != null && package.name == "red.sim.lightvolumes" && package.version == "3.0.1")
                    Assert.AreEqual("Invalid Light Volume settings. Kept the current volume.", a.LightingNotice);
                else
                    StringAssert.Contains("custom bake API are required", a.LightingNotice);
            }
        }

        [Test]
        public void RenderedMeshUsesNewLightmapChannelAfterInPlaceUpdate()
        {
            if (SystemInfo.graphicsDeviceType == UnityEngine.Rendering.GraphicsDeviceType.Null ||
                UnityEngine.Rendering.GraphicsSettings.currentRenderPipeline)
                Assert.Ignore("Requires a graphics device and the built-in Standard shader.");
            var a = new LiveLinkApplier();
            MakeObject(a, 711, "Chart refresh");
            var go = a.Objects[711];
            var save = typeof(LiveLinkApplier).GetMethod("StoreMesh",
                System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic);
            Mesh Store(float u)
            {
                var mesh = new Mesh { name = "Chart refresh" };
                mesh.vertices = new[] { Vector3.zero, Vector3.up, Vector3.right };
                mesh.triangles = new[] { 0, 1, 2 };
                mesh.RecalculateNormals();
                mesh.uv = new[] { Vector2.zero, Vector2.up, Vector2.right };
                if (u >= 0) mesh.uv2 = Enumerable.Repeat(new Vector2(u, .5f), 3).ToArray();
                return (Mesh)save.Invoke(a, new object[] { go, 0, mesh });
            }
            var filter = go.GetComponent<MeshFilter>();
            filter.sharedMesh = Store(-1);
            var original = filter.sharedMesh;
            manualMeshPath = AssetDatabase.GetAssetPath(original);
            var r = go.GetComponent<MeshRenderer>();
            var mat = new Material(Shader.Find("Standard"));
            var page = new Texture2D(2, 1, TextureFormat.RGBAFloat, false, true);
            var pixel = new Texture2D(1, 1, TextureFormat.RGBA32, false, true);
            var rt = RenderTexture.GetTemporary(32, 32, 24);
            var prior = RenderTexture.active;
            var maps = LightmapSettings.lightmaps;
            var mode = LightmapSettings.lightmapsMode;
            var cam = new GameObject("Chart probe").AddComponent<Camera>();
            try
            {
                go.layer = 30;
                cam.enabled = false;
                cam.cullingMask = 1 << go.layer;
                cam.transform.position = new Vector3(.25f, .25f, -1);
                cam.targetTexture = rt;
                r.sharedMaterial = mat;
                cam.Render(); // Force the uncharted mesh onto the GPU first.
                page.SetPixels(new[] { Color.red, Color.green });
                page.Apply();
                LightmapSettings.lightmapsMode = LightmapsMode.NonDirectional;
                LightmapSettings.lightmaps = new[] { new LightmapData { lightmapColor = page } };
                foreach (float u in new[] { .75f, .25f })
                {
                    filter.sharedMesh = Store(u);
                    Assert.AreSame(original, filter.sharedMesh);
                    r.lightmapScaleOffset = new Vector4(1, 1, 0, 0);
                    r.lightmapIndex = 0;
                    cam.Render();
                    RenderTexture.active = rt;
                    pixel.ReadPixels(new Rect(16,16,1,1), 0, 0);
                    var c = pixel.GetPixel(0, 0);
                    Assert.Greater(u > .5f ? c.g - c.r : c.r - c.g, .25f, "Stale chart on GPU");
                }
                Assert.AreSame(original, Store(-1));
                Assert.IsEmpty(original.uv2);
            }
            finally
            {
                r.lightmapIndex = -1;
                LightmapSettings.lightmapsMode = mode;
                LightmapSettings.lightmaps = maps;
                cam.targetTexture = null;
                RenderTexture.active = prior;
                RenderTexture.ReleaseTemporary(rt);
                Object.DestroyImmediate(cam.gameObject);
                Object.DestroyImmediate(mat);
                Object.DestroyImmediate(page);
                Object.DestroyImmediate(pixel);
            }
        }

        static bool CanReceiveReflection1675(LiveLinkApplier applier, GameObject owner)
        {
            var method = typeof(LiveLinkApplier).GetMethod("CurrentReflectionOwner",
                System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic);
            Assert.NotNull(method);
            return (bool)method.Invoke(applier, new object[] { owner, null });
        }

        [Test]
        public void HiddenRenderer1675KeepsItsProbeThroughDelayedMeshAndSceneReload()
        {
            const string hidden = "{'t':'object','id':42,'kind':'mesh','active':true," +
                "'renderMesh':false,'hasRenderer':true}";
            const string shown = "{'t':'object','id':42,'kind':'mesh','active':true,'renderMesh':true}";
            var a = new LiveLinkApplier();
            Apply(a, hidden.Replace((char)39, '"'));
            var owner = a.Objects[42];
            Assert.IsTrue(owner.activeInHierarchy);
            Assert.IsFalse(owner.GetComponent<MeshRenderer>().enabled);
            Assert.IsTrue(CanReceiveReflection1675(a, owner));
            Apply(a, "{\"t\":\"reflectionprobe\",\"id\":42,\"mode\":\"baked\",\"size\":[10,10,10]}");
            var probe = owner.GetComponent<ReflectionProbe>();
            Assert.IsTrue(probe && probe.enabled, a.LightingNotice);

            // The mesh can arrive after Unity has rebuilt the receiver's components.
            Object.DestroyImmediate(owner.GetComponent<MeshRenderer>());
            ApplyMesh(a, 42);
            Assert.IsFalse(owner.GetComponent<MeshRenderer>().enabled);
            Assert.IsTrue(CanReceiveReflection1675(a, owner));
            SaveAndReopen();

            a = new LiveLinkApplier();
            owner = a.Objects[42];
            var renderer = owner.GetComponent<MeshRenderer>();
            Assert.IsFalse(renderer.enabled);
            Assert.IsTrue(owner.GetComponent<ReflectionProbe>().enabled);
            Assert.IsTrue(CanReceiveReflection1675(a, owner));
            Apply(a, shown.Replace((char)39, '"'));
            Assert.IsTrue(renderer.enabled);

            // A second show message must respect an independent Unity-side edit.
            renderer.enabled = false;
            Apply(a, shown.Replace((char)39, '"'));
            Assert.IsFalse(renderer.enabled);
            Assert.IsTrue(CanReceiveReflection1675(a, owner));
        }

        [TestCase("")]
        [TestCase(",\"hasRenderer\":false")]
        public void HiddenRenderer1675ExcludesFittingMeshesFromReflectionOwnership(string rendererFlag)
        {
            var a = new LiveLinkApplier();
            Apply(a, "{\"t\":\"object\",\"id\":43,\"kind\":\"mesh\",\"active\":true," +
                "\"renderMesh\":false,\"hasCollider\":true" + rendererFlag + "}");
            ApplyMesh(a, 43);
            var owner = a.Objects[43];
            Assert.IsFalse(owner.GetComponent<MeshRenderer>().enabled);
            Assert.IsFalse(CanReceiveReflection1675(a, owner));
            SaveAndReopen();

            a = new LiveLinkApplier();
            owner = a.Objects[43];
            Assert.IsFalse(owner.GetComponent<MeshRenderer>().enabled);
            Assert.IsFalse(CanReceiveReflection1675(a, owner));
        }

        [Test]
        public void BlockoutTriggerHelperRemainsInvisibleAfterRemovalAndResync()
        {
            var a = new LiveLinkApplier();
            const string helper = "{\"t\":\"object\",\"id\":868,\"kind\":\"mesh\",\"name\":\"Sensor\",\"renderMesh\":false,\"hasCollider\":true}";
            Apply(a, helper);
            ApplyMesh(a, 868);
            var go = a.Objects[868];
            var renderer = go.GetComponent<MeshRenderer>();
            Assert.IsFalse(renderer.enabled);
            Apply(a, SetHeader + "1" + SetBody + Jamb.Replace("false", "true") + "]}");
            Assert.IsTrue(go.GetComponentInChildren<BoxCollider>().isTrigger);
            Apply(a, helper.Replace("true", "false"));
            Assert.IsEmpty(go.GetComponentsInChildren<Collider>(true));
            Assert.IsFalse(renderer.enabled);
            var next = new LiveLinkApplier();
            Apply(next, helper.Replace("true", "false"));
            Assert.IsFalse(renderer.enabled);
            Apply(next, "{\"t\":\"object\",\"id\":868,\"name\":\"Trigger Box\",\"kind\":\"mesh\",\"renderMesh\":true,\"materials\":[1]}");
            Assert.IsTrue(renderer.enabled);
        }

        [TestCase("unchanged")]
        [TestCase("two-key")]
        [TestCase("sampler-hit")]
        [TestCase("pixel-hit")]
        [TestCase("property-hit")]
        [TestCase("toon")]
        [TestCase("toon-property")]
        [TestCase("pixels")]
        [TestCase("normal")]
        [TestCase("sampler")]
        [TestCase("property")]
        [TestCase("token")]
        [TestCase("foreign")]
        [TestCase("local")]
        public void PairedSurfaceReplayKeepsSavedReferencesAfterReload(string change)
        {
            bool toon = change == "toon" || change == "toon-property";
            if (toon) Assume.That(Shader.Find("lilToon"), Is.Not.Null, "Requires the installed lilToon shader.");
            var type = typeof(LiveLinkApplier);
            const System.Reflection.BindingFlags method =
                System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic;
            const System.Reflection.BindingFlags field =
                System.Reflection.BindingFlags.Static | System.Reflection.BindingFlags.NonPublic;
            scenePath = AssetDatabase.GenerateUniqueAssetPath("Assets/SharedSurface.unity");
            Assert.IsTrue(EditorSceneManager.SaveScene(testScene, scenePath));
            string key = (string)type.GetMethod("SceneKey", field).Invoke(null, null);
            string project = System.Guid.NewGuid().ToString("N");
            string pair = project + "/b/s";
            string hash = Hash128.Compute(pair).ToString();
            string journal = key + "." + hash + ".";
            LiveLinkApplier a = null;
            void Send(string text, byte[] bytes = null) => Apply(a, text.Replace('\'', '"'), bytes);
            void Connect()
            {
                a = new LiveLinkApplier();
                Assume.That(a.Pipeline, Is.EqualTo("builtin").Or.EqualTo("urp"));
                type.GetMethod("Hello", method).Invoke(a, null);
                string peer = "'peer':'" + a.Peer + "','session':'ss','scene':'s'";
                Send("{'t':'ll125','v':1,'ready':true," + peer + "}");
                Send("{'t':'sync126','project':'" + project + "','branch':'b','mode':'protect'," + peer + "}");
                Send("{'t':'sync','objects':2}");
            }
            void Surface(bool changed)
            {
                string scale = changed ? "[2,1]" : "[1,1]";
                string gltf = toon ? "{'extensions':{'BLENDITY_toon':{'lilToon':true,'Lil Light Min Limit':" +
                    (changed ? "0.75" : "0.25") + "}}}" : "{}";
                Send("{'t':'material','key':1,'material126':'tile','name':'Tiles','gltf':" + gltf + ",'scale':" +
                    (toon ? "[1,1]" : scale) + ",'maps':{'Base Map':{'texture':3},'Normal Map':{'texture':4,'non_color':true}," +
                    "'Metallic Map':{'texture':5,'non_color':true}}}");
                foreach (int id in new[] { 71, 72 })
                    Send("{'t':'object','id':" + id + ",'kind':'mesh','materials':[1]}");
                Send("{'t':'sync_end'}");
            }
            void Maps(bool replaying)
            {
                var image = new Texture2D(2, 2, TextureFormat.RGBA32, false);
                try
                {
                    foreach (int id in new[] { 3, 4, 5 })
                    {
                        bool different = replaying && (change == "pixels" && id == 3 || change == "normal" && id == 4);
                        image.SetPixels(new[] { different ? Color.black : Color.red,
                            Color.green, Color.blue, Color.white });
                        image.Apply();
                        var bytes = image.EncodeToPNG();
                        Send("{'t':'texture','key':" + id + ",'name':'Tile" + id + "','non_color':" +
                            (id == 3 ? "false" : "true") + ",'bin':" + bytes.Length + "}", bytes);
                    }
                }
                finally { Object.DestroyImmediate(image); }
            }
            Material unrelated = null;
            try
            {
                EditorPrefs.SetString(key, pair);
                Connect();
                Surface(false);
                Maps(false);
                var first = a.Objects[71].GetComponent<MeshRenderer>().sharedMaterial;
                Assert.AreSame(first, a.Objects[72].GetComponent<MeshRenderer>().sharedMaterial);
                var external = new GameObject("Local reference", typeof(MeshRenderer)).GetComponent<MeshRenderer>();
                external.sharedMaterial = first;
                type.GetMethod("CloseReceiver", method).Invoke(a, null);
                a = null;
                Assert.IsTrue(EditorSceneManager.SaveScene(testScene, scenePath));
                Assert.IsTrue(EditorSceneManager.CloseScene(testScene, true));
                testScene = EditorSceneManager.OpenScene(scenePath, OpenSceneMode.Additive);
                SceneManager.SetActiveScene(testScene);
                external = GameObject.Find("Local reference").GetComponent<MeshRenderer>();
                var saved = external.sharedMaterial;
                var slots = saved.GetTexturePropertyNameIDs().Where(id => saved.GetTexture(id)).ToArray();
                var maps = slots.Select(id => saved.GetTexture(id)).ToArray();
                if (toon)
                {
                    Assert.That(saved.shader.name, Does.Contain("lilToon"));
                    Assert.AreEqual(0.25f, saved.GetFloat("_LightMinLimit"));
                    Assert.IsNotNull(saved.mainTexture);
                }
                else Assert.AreEqual(3, maps.Length);
                unrelated = new Material(saved) { name = saved.name };
                var other = new GameObject("Unrelated reference", typeof(MeshRenderer)).GetComponent<MeshRenderer>();
                other.sharedMaterial = unrelated;
                // A scene reopen can leave managed wrappers alive. Drop the weak
                // token explicitly to exercise the same loss as a domain reload.
                var tokens = (System.Runtime.CompilerServices.ConditionalWeakTable<Material, string>)
                    type.GetField("materialTokens", field).GetValue(null);
                tokens.Remove(saved);
                if (change == "token") tokens.Add(saved, "different");
                if (change == "sampler") saved.mainTexture.filterMode = FilterMode.Point;
                Connect();
                if (change == "local") saved.mainTextureOffset = Vector2.one;
                var renderer = a.Objects[71].GetComponent<MeshRenderer>();
                Assert.AreSame(saved, renderer.sharedMaterial);
                if (change == "foreign")
                    renderer.sharedMaterial = new Material(saved) { name = saved.name };
                if (change == "foreign" || change == "local")
                {
                    var local = renderer.sharedMaterial;
                    Assert.Throws<System.FormatException>(() => Surface(false));
                    Assert.AreSame(local, renderer.sharedMaterial);
                    Assert.AreSame(saved, external.sharedMaterial);
                    return;
                }
                Surface(change == "property" || change == "toon-property");
                Maps(true);
                var result = renderer.sharedMaterial;
                Assert.AreSame(result, a.Objects[72].GetComponent<MeshRenderer>().sharedMaterial);
                Assert.AreSame(saved, external.sharedMaterial);
                Assert.AreSame(unrelated, other.sharedMaterial);
                Assert.AreEqual(Color.red, ((Texture2D)saved.mainTexture).GetPixel(0, 0));
                foreach (int id in slots)
                {
                    Assert.AreSame(saved.GetTexture(id), unrelated.GetTexture(id));
                    if (change == "unchanged" || change == "toon")
                        Assert.AreSame(saved.GetTexture(id), result.GetTexture(id));
                }
                CollectionAssert.AreEqual(maps, slots.Select(id => saved.GetTexture(id)));
                if (change == "two-key" || change == "sampler-hit" || change == "pixel-hit" || change == "property-hit")
                {
                    Assert.AreSame(saved, result);
                    if (change == "two-key")
                        Send("{'t':'material','key':2,'material126':'other','name':'Tiles','gltf':{},'scale':[1,1]," +
                            "'maps':{'Base Map':{'texture':3},'Normal Map':{'texture':4,'non_color':true}," +
                            "'Metallic Map':{'texture':5,'non_color':true}}}");
                    if (change == "sampler-hit") saved.mainTexture.filterMode = FilterMode.Point;
                    if (change == "pixel-hit")
                    {
                        var painted = (Texture2D)saved.mainTexture;
                        painted.SetPixel(0, 0, Color.black);
                        painted.Apply();
                    }
                    if (change == "property-hit") saved.mainTextureOffset = Vector2.one;
                    // A fresh renderer exercises the cache even when the existing
                    // renderers would reject a local property edit before lookup.
                    int id = change == "property-hit" ? 73 : 72;
                    Send("{'t':'object','id':" + id + ",'kind':'mesh','materials':[" + (change == "two-key" ? "2" : "1") + "]}");
                    var second = a.Objects[id].GetComponent<MeshRenderer>().sharedMaterial;
                    Assert.AreNotSame(saved, second);
                    Assert.AreNotSame(saved.mainTexture, second.mainTexture);
                    Assert.AreSame(saved, external.sharedMaterial);
                    Assert.IsTrue(tokens.TryGetValue(saved, out string savedToken));
                    Assert.IsTrue(tokens.TryGetValue(second, out string secondToken));
                    Assert.AreEqual("tile", savedToken);
                    Assert.AreEqual(change == "two-key" ? "other" : "tile", secondToken);
                    if (change == "sampler-hit") Assert.AreEqual(FilterMode.Point, saved.mainTexture.filterMode);
                    if (change == "pixel-hit")
                    {
                        Assert.AreEqual(Color.black, ((Texture2D)saved.mainTexture).GetPixel(0, 0));
                        Assert.AreEqual(Color.red, ((Texture2D)second.mainTexture).GetPixel(0, 0));
                    }
                    if (change == "property-hit")
                    {
                        Assert.AreEqual(Vector2.one, saved.mainTextureOffset);
                        Assert.AreEqual(Vector2.zero, second.mainTextureOffset);
                        Assert.AreSame(saved, renderer.sharedMaterial);
                    }
                }
                else if (change == "unchanged" || change == "toon")
                    Assert.AreSame(saved, result);
                else if (change == "toon-property")
                {
                    Assert.AreNotSame(saved, result);
                    Assert.AreEqual(0.75f, result.GetFloat("_LightMinLimit"));
                    Assert.AreEqual(0.25f, saved.GetFloat("_LightMinLimit"));
                }
                else
                {
                    Assert.AreNotSame(saved, result);
                    Assert.AreEqual(change == "property" ? new Vector2(2, 1) : Vector2.one, result.mainTextureScale);
                    Assert.AreEqual(change == "pixels" ? Color.black : Color.red, ((Texture2D)result.mainTexture).GetPixel(0, 0));
                    Assert.AreEqual(change == "normal" ? Color.black : Color.red,
                        ((Texture2D)result.GetTexture("_BumpMap")).GetPixel(0, 0));
                    Assert.AreEqual(Color.red, ((Texture2D)saved.GetTexture("_BumpMap")).GetPixel(0, 0));
                    if (change == "sampler") Assert.AreEqual(FilterMode.Point, saved.mainTexture.filterMode);
                }
            }
            finally
            {
                if (unrelated) Object.DestroyImmediate(unrelated);
                if (a != null) type.GetMethod("CloseReceiver", method).Invoke(a, null);
                foreach (string item in new[] { key, "Blendity.PairOwner." + hash, journal + "71.created",
                    journal + "72.created", journal + "73.created", journal + "inventory" })
                    EditorPrefs.DeleteKey(item);
            }
        }

        [Test]
        public void BlockoutTexturesKeepSlotTransformsAndLocalReplacements()
        {
            var a = new LiveLinkApplier();
            const string obj = "{\"t\":\"object\",\"id\":72,\"kind\":\"mesh\",\"renderMesh\":true,\"materials\":[1,2]}";
            Apply(a, obj);
            ApplyMesh(a, 72);
            var r = a.Objects[72].GetComponent<MeshRenderer>();
            const string map = "{\"t\":\"material\",\"key\":1,\"gltf\":{},\"scale\":[2,3],\"offset\":[0.25,0.5],\"maps\":{\"Base Map\":{\"texture\":7}}}";
            Apply(a, map);
            Apply(a, "{\"t\":\"material\",\"key\":2,\"name\":\"Floor\",\"gltf\":{}}");
            var t = new Texture2D(2, 2, TextureFormat.RGBA32, false);
            t.SetPixels(new[] { Color.red, Color.green, Color.blue, Color.white });
            t.Apply();
            byte[] bytes = t.EncodeToPNG();
            Object.DestroyImmediate(t);
            Apply(a, "{\"t\":\"texture\",\"key\":7,\"bin\":" + bytes.Length + "}", bytes);
            Assert.AreEqual(2, r.sharedMaterials.Length);
            var wall = r.sharedMaterials[0];
            Assert.AreEqual(new Vector2(2,3), wall.mainTextureScale);
            Assert.AreEqual(new Vector2(.25f,.5f), wall.mainTextureOffset);
            Assert.AreEqual(Color.red, ((Texture2D)wall.mainTexture).GetPixel(0,0));
            Assert.AreEqual(Color.blue, ((Texture2D)wall.mainTexture).GetPixel(0,1));
            Assert.AreEqual("Floor", r.sharedMaterials[1].name);
            var local = new Material(wall.shader);
            try
            {
                r.sharedMaterials = new[] { wall, local };
                var fresh = new LiveLinkApplier();
                Apply(fresh, map.Replace("[2,3]", "[4,5]"));
                Apply(fresh, obj);
                Assert.AreEqual(new Vector2(4,5), r.sharedMaterials[0].mainTextureScale);
                Assert.AreSame(local, r.sharedMaterials[1]);
            }
            finally { Object.DestroyImmediate(local); }

            CheckExplicitSurfaceNames(bytes);
        }

        static void CheckExplicitSurfaceNames(byte[] bytes)
        {
            var a = Session();
            Apply(a, "{\"t\":\"object\",\"id\":74,\"kind\":\"mesh\",\"materials\":[4,5]}");
            ApplyMesh(a, 74);
            var renderer = a.Objects[74].GetComponent<MeshRenderer>();
            string texture = "{\"t\":\"texture\",\"key\":7,\"bin\":" + bytes.Length;
            Apply(a, texture + "}", bytes);

            void Surface(int key, int revision, string gltfName = null, string topName = null,
                         string roughness = "0.25", bool textured = true)
            {
                string binding = ",'peer':'" + a.Peer + "','scene':'" + a.Scene + "','session':'" + a.Session + "'";
                string name = topName == null ? "" : ",'name':'" + topName + "'";
                string gltf = gltfName == null ? "" : "'name':'" + gltfName + "',";
                string maps = textured ? "{'Base Map':{'texture':7}}" : "{}";
                string frame = "{'t':'ll125_materials','v':1,'version':1,'feature':'materials'" + binding +
                    ",'owner':'74','key':" + key + ",'revision':'" + revision + "'" + name +
                    ",'gltf':{" + gltf + "'pbrMetallicRoughness':{'baseColorFactor':[0.25,0.5,0.75,1]," +
                    "'metallicFactor':0.625,'roughnessFactor':" + roughness + "}}," +
                    "'surface':{'version':1,'scale':[2,3],'offset':[0.25,0.5]}," +
                    "'maps':" + maps + "}";
                Apply(a, frame.Replace('\'','"'));
            }

            Surface(4, 1, "Room Exterior", textured: false);
            Assert.AreEqual("Room Exterior", renderer.sharedMaterials[0].name);
            Surface(4, 2, "Ignored glTF Name", "Room Exterior Painted Oak");
            Assert.AreEqual("Room Exterior Painted Oak", renderer.sharedMaterials[0].name);
            Surface(4, 3, "Room Exterior  Brushed Stone", "  ");
            Assert.AreEqual("Room Exterior  Brushed Stone", renderer.sharedMaterials[0].name);
            Surface(4, 4);
            Assert.AreEqual("Room Exterior  Brushed Stone", renderer.sharedMaterials[0].name);

            var valid = renderer.sharedMaterials[0];
            Surface(4, 5, "Rejected Name", roughness: "2");
            Assert.AreSame(valid, renderer.sharedMaterials[0]);

            Surface(4, 6, roughness: "0.125");
            Assert.AreEqual("Room Exterior  Brushed Stone", renderer.sharedMaterials[0].name);
            Surface(5, 1);
            Apply(a, texture + ",\"name\":\"Refreshed Base Map\"}", bytes);
            var mats = renderer.sharedMaterials;
            Assert.AreEqual("Room Exterior  Brushed Stone", mats[0].name);
            Assert.AreEqual("Blendity surface 5", mats[1].name);
            Assert.AreEqual(.875f, mats[0].GetFloat(a.Pipeline == "builtin" ? "_Glossiness" : "_Smoothness"), .001f);
            Assert.AreEqual(.625f, mats[0].GetFloat("_Metallic"), .001f);
            Assert.AreEqual(Mathf.LinearToGammaSpace(.25f), mats[0].color.r, .001f);
            Assert.AreEqual(new Vector2(2,3), mats[0].mainTextureScale);
            Assert.AreEqual(new Vector2(.25f,.5f), mats[0].mainTextureOffset);
            var baseMap = mats[0].mainTexture as Texture2D;
            Assert.IsNotNull(baseMap);
            Assert.AreEqual("Refreshed Base Map", baseMap.name);
            Assert.AreEqual(Color.red, baseMap.GetPixel(0,0));

            var localShader = Shader.Find("Unlit/Color");
            Assert.IsNotNull(localShader);
            mats[0].shader = localShader;
            var local = new Material(mats[1]) { name = "Local Floor" };
            try
            {
                renderer.sharedMaterials = new[] { mats[0], local };
                Surface(4, 7, "Remote Exterior");
                Surface(5, 2, "Remote Floor");
                Assert.AreSame(mats[0], renderer.sharedMaterials[0]);
                Assert.AreSame(localShader, renderer.sharedMaterials[0].shader);
                Assert.AreEqual("Room Exterior  Brushed Stone", renderer.sharedMaterials[0].name);
                Assert.AreSame(local, renderer.sharedMaterials[1]);
                Assert.AreEqual("Local Floor", renderer.sharedMaterials[1].name);
            }
            finally { Object.DestroyImmediate(local); }
        }

        [TestCase("tint")]
        [TestCase("queue")]
        [TestCase("instancing")]
        public void BlockoutReconnectRecoversBlankLegacySurfaceOnlyAfterTextureArrives(string edit)
        {
            const string obj = "{\"t\":\"object\",\"id\":73,\"kind\":\"mesh\",\"materials\":[1,1]}";
            var a = new LiveLinkApplier();
            Apply(a, obj);
            ApplyMesh(a, 73);
            var r = a.Objects[73].GetComponent<MeshRenderer>();
            var blank = new Material(Shader.Find("Standard")) { name = "Blendity surface 2",
                color = new Color(.8f, .8f, .8f, 1).gamma };
            var edited = new Material(blank) { name = blank.name };
            if (edit == "queue") edited.renderQueue = 3000;
            else if (edit == "instancing") edited.enableInstancing = true;
            else edited.color = Color.red;
            var image = new Texture2D(2, 2);
            try
            {
                r.sharedMaterials = new[] { blank, edited };
                var link = r.GetComponent<BlendityLink>();
                link.LinkedMaterials = null;
                link.LinkedShaders = null;
                var fresh = new LiveLinkApplier();
                Apply(fresh, obj);
                Apply(fresh, "{\"t\":\"material\",\"key\":1,\"name\":\"Ceiling\",\"gltf\":{},\"maps\":{\"Base Map\":{\"texture\":7}}}");
                Assert.AreSame(blank, r.sharedMaterials[0]);
                var bytes = image.EncodeToPNG();
                Apply(fresh, "{\"t\":\"texture\",\"key\":7,\"bin\":" + bytes.Length + "}", bytes);
                Assert.AreEqual("Ceiling", r.sharedMaterials[0].name);
                Assert.IsNotNull(r.sharedMaterials[0].mainTexture);
                Assert.AreSame(edited, r.sharedMaterials[1]);
            }
            finally
            {
                Object.DestroyImmediate(blank);
                Object.DestroyImmediate(edited);
                Object.DestroyImmediate(image);
            }
        }

        [Test]
        public void InitialSyncEndsAfterRejectedAndHeldOwnersWithoutClaimingTheirMeshes()
        {
            const System.Reflection.BindingFlags flags = System.Reflection.BindingFlags.Instance |
                System.Reflection.BindingFlags.NonPublic;
            var a = new LiveLinkApplier();
            Apply(a, "{\"t\":\"sync\",\"objects\":3}");
            MakeObject(a, 71, "Frame");
            MakeObject(a, 72, "Door");
            MakeObject(a, 73, "Held");
            Apply(a, "{\"t\":\"sync_end\",\"baseMeshes\":3}");
            Apply(a, "{\"t\":\"mesh\",\"id\":71,\"bin\":3}", new byte[3]);
            Apply(a, "{\"t\":\"mesh\",\"id\":71,\"bin\":3}", new byte[3]);
            ApplyMesh(a, 72);
            Assert.IsNull(a.Objects[71].GetComponent<MeshFilter>().sharedMesh);
            typeof(LiveLinkApplier).GetMethod("SkipBase", flags).Invoke(a, new object[] { 99L });
            StringAssert.Contains("Applying meshes 1 / 3 (1 skipped)", a.ImportProgress);
            typeof(LiveLinkApplier).GetMethod("SkipBase", flags).Invoke(a, new object[] { 73L });
            a.FlushMeshAssets();
            typeof(LiveLinkApplier).GetMethod("SettleInitial", flags).Invoke(a,
                new object[] { new System.Func<bool>(() => true) });
            Assert.IsFalse((bool)typeof(LiveLinkApplier).GetProperty("InitialImport", flags).GetValue(a));
            Assert.AreEqual("Meshes applied 1 / 3 (2 skipped)", a.ImportProgress);
            ApplyMesh(a, 71);
            Assert.AreEqual("Meshes applied 2 / 3 (1 skipped)", a.ImportProgress);
        }

        [TestCase(false)]
        [TestCase(true)]
        public void InitialSyncPartialBatchOnlyRemovesItsUnboundAsset(bool claimed)
        {
            const System.Reflection.BindingFlags flags = System.Reflection.BindingFlags.Instance |
                System.Reflection.BindingFlags.NonPublic;
            var a = new LiveLinkApplier();
            string prefix = "Partial" + System.Guid.NewGuid().ToString("N");
            Apply(a, "{\"t\":\"sync\",\"objects\":3}");
            foreach (int id in new[] { 71, 72, 73 }) MakeObject(a, id, prefix + id);
            Apply(a, "{\"t\":\"sync_end\",\"baseMeshes\":3}");
            ApplyMesh(a, 71);
            var original = a.Objects[71].GetComponent<MeshFilter>().sharedMesh;
            string guid = MeshGuid(original);
            var frames = new List<LiveLinkMessage>();
            foreach (int id in new[] { 72, 73 })
                frames.Add(new LiveLinkMessage { Json = new Dictionary<string, object> {
                    ["t"] = "mesh", ["id"] = (double)id, ["verts"] = 6.0 }, Bin = TwoSubmeshes() });
            string path = MeshFolder + prefix + "72.asset";
            string second = MeshFolder + prefix + "73.asset";
            Assert.IsFalse(File.Exists(path) || File.Exists(second));
            var external = new GameObject("Local mesh reference", typeof(MeshFilter)).GetComponent<MeshFilter>();
            System.Action<int, Mesh> interrupt = (count, mesh) =>
            {
                Assert.AreEqual(1, count);
                if (claimed)
                    external.sharedMesh = mesh;
                throw new IOException("Interrupted after first mesh");
            };
            var method = typeof(LiveLinkApplier).GetMethod("CreateInitialBatch", flags);
            var error = Assert.Throws<System.Reflection.TargetInvocationException>(() =>
                method.Invoke(a, new object[] { frames, interrupt }));
            Assert.IsInstanceOf<IOException>(error.InnerException);
            Assert.AreEqual("Interrupted after first mesh", error.InnerException.Message);
            Assert.AreEqual(claimed, File.Exists(path));
            Assert.AreEqual(claimed, File.Exists(path + ".meta"));
            if (claimed) Assert.AreSame(external.sharedMesh, AssetDatabase.LoadMainAssetAtPath(path));
            Assert.IsFalse(File.Exists(second) || File.Exists(second + ".meta"));
            Assert.AreEqual(guid, MeshGuid(original));
            Assert.AreSame(original, a.Objects[71].GetComponent<MeshFilter>().sharedMesh);
            Assert.IsNull(a.Objects[72].GetComponent<MeshFilter>().sharedMesh);
            Assert.IsNull(a.Objects[73].GetComponent<MeshFilter>().sharedMesh);
            Assert.AreEqual("Applying meshes 1 / 3", a.ImportProgress);
            // A retry must be able to import immediately with the original name.
            if (!claimed)
            {
                ApplyMesh(a, 72);
                Assert.AreEqual(path, AssetDatabase.GetAssetPath(a.Objects[72].GetComponent<MeshFilter>().sharedMesh));
            }
        }

        [Test]
        public void InitialSyncBatchVerifiesAndReusesEachAssetGuid()
        {
            const System.Reflection.BindingFlags flags = System.Reflection.BindingFlags.Instance |
                System.Reflection.BindingFlags.NonPublic;
            var a = new LiveLinkApplier();
            string prefix = "Test" + System.Guid.NewGuid().ToString("N");
            Apply(a, "{\"t\":\"sync\",\"objects\":3}");
            foreach (int id in new[] { 71, 72, 73 }) MakeObject(a, id, prefix + id);
            Apply(a, "{\"t\":\"sync_end\",\"baseMeshes\":3}");
            ApplyMesh(a, 71); // Creates the folder through the ordinary path.
            var frames = new List<LiveLinkMessage>();
            foreach (int id in new[] { 72, 73 })
                frames.Add(new LiveLinkMessage { Json = new Dictionary<string, object> {
                    ["t"] = "mesh", ["id"] = (double)id, ["verts"] = 6.0 }, Bin = TwoSubmeshes() });
            var type = typeof(LiveLinkApplier);
            foreach (var frame in frames)
                Assert.IsTrue((bool)type.GetMethod("CanBatchBase", flags).Invoke(a, new object[] { frame }));
            type.GetMethod("ApplyInitialBatch", flags).Invoke(a, new object[] { frames });
            a.FlushMeshAssets();
            Assert.AreEqual("Meshes applied 3 / 3", a.ImportProgress);
            var guids = new List<string>();
            foreach (int id in new[] { 72, 73 })
            {
                var mesh = a.Objects[id].GetComponent<MeshFilter>().sharedMesh;
                var guid = MeshGuid(mesh);
                Assert.IsNotEmpty(guid);
                Assert.AreSame(mesh, AssetDatabase.LoadMainAssetAtPath(AssetDatabase.GUIDToAssetPath(guid)));
                Assert.AreEqual(prefix + id, mesh.name);
                guids.Add(guid);
                ApplyMesh(a, id);
                Assert.AreEqual(guid, MeshGuid(a.Objects[id].GetComponent<MeshFilter>().sharedMesh));
            }
            Assert.AreNotEqual(guids[0], guids[1]);
        }

        [Test]
        public void InitialSyncCountsAppliedMeshesOnceAcrossSnapshotBoundaries()
        {
            var a = new LiveLinkApplier();
            Assert.AreEqual("", a.ImportProgress);
            Apply(a, "{\"t\":\"sync\",\"objects\":3}");
            MakeObject(a, 71, "Frame");
            MakeObject(a, 72, "Door");
            Apply(a, "{\"t\":\"object\",\"id\":73,\"kind\":\"empty\"}");
            Assert.AreEqual("Registering objects 3 / 3", a.ImportProgress);
            ApplyMesh(a, 71);
            Apply(a, "{\"t\":\"sync_end\",\"baseMeshes\":2}");
            Assert.AreEqual("Applying meshes 1 / 2", a.ImportProgress);
            ApplyMesh(a, 71);
            ApplyMesh(a, 71, 1);
            ApplyMesh(a, 99);
            Assert.AreEqual("Applying meshes 1 / 2", a.ImportProgress);
            ApplyMesh(a, 72);
            StringAssert.StartsWith("Meshes applied 2 / 2", a.ImportProgress);
            a.FlushMeshAssets();
            Assert.AreEqual("Meshes applied 2 / 2", a.ImportProgress);

            // A new snapshot must count fresh deliveries, even with the same owners.
            var old = a.Objects[71].GetComponent<MeshFilter>().sharedMesh;
            Apply(a, "{\"t\":\"sync\",\"objects\":1}");
            MakeObject(a, 71, "Frame");
            Apply(a, "{\"t\":\"sync_end\",\"baseMeshes\":1}");
            Assert.AreEqual("Applying meshes 0 / 1", a.ImportProgress);
            ApplyMesh(a, 72);
            Assert.AreEqual("Applying meshes 0 / 1", a.ImportProgress);
            ApplyMesh(a, 71);
            Assert.AreSame(old, a.Objects[71].GetComponent<MeshFilter>().sharedMesh);
            Apply(a, "{\"t\":\"delete\",\"id\":71}");
            ApplyMesh(a, 71);
            Assert.AreEqual("Meshes applied 0", a.ImportProgress);
        }

        [Test]
        public void InitialSyncHandlesLegacyCountsAndRejectsImpossibleTotals()
        {
            var a = new LiveLinkApplier();
            Apply(a, "{\"t\":\"sync\",\"objects\":1}");
            MakeObject(a, 71, "Frame");
            Apply(a, "{\"t\":\"sync_end\"}");
            ApplyMesh(a, 71);
            a.FlushMeshAssets();
            Assert.AreEqual("Meshes applied 1", a.ImportProgress);
            Apply(a, "{\"t\":\"sync\",\"objects\":1}");
            MakeObject(a, 71, "Frame");
            foreach (string invalid in new[] { "-1", "0.5", "2", "false" })
                Assert.Throws<System.FormatException>(() =>
                    Apply(a, "{\"t\":\"sync_end\",\"baseMeshes\":" + invalid + "}"));
            Assert.AreEqual("Registering objects 1 / 1", a.ImportProgress);
        }

        [Test]
        public void InitialSyncYieldsBetweenPendingWritesAndFlushesOnSave()
        {
            const System.Reflection.BindingFlags flags = System.Reflection.BindingFlags.Instance |
                System.Reflection.BindingFlags.NonPublic;
            var type = typeof(LiveLinkApplier);
            var budget = typeof(LiveLinkClient).GetMethod("ImportBudget", System.Reflection.BindingFlags.Static |
                System.Reflection.BindingFlags.NonPublic);
            double Budget(bool editing, bool busy) => (double)budget.Invoke(null, new object[] { editing, busy });
            Assert.Less(Budget(true, false), Budget(false, true));
            Assert.Less(Budget(false, true), Budget(false, false));
            var a = new LiveLinkApplier();
            Apply(a, "{\"t\":\"sync\",\"objects\":2}");
            MakeObject(a, 71, "Frame");
            MakeObject(a, 72, "Door");
            Apply(a, "{\"t\":\"sync_end\",\"baseMeshes\":2}");
            ApplyMesh(a, 71);
            ApplyMesh(a, 72);
            a.FlushMeshAssets();
            var pending = (Dictionary<Mesh, double>)type.GetField("meshStale", flags).GetValue(a);
            foreach (var go in a.Objects.Values)
                pending.Add(go.GetComponent<MeshFilter>().sharedMesh, -1);
            var tick = type.GetMethod("SettleInitial", flags);
            void Tick() => tick.Invoke(a, new object[] { new System.Func<bool>(() => true) });
            StringAssert.Contains("Finishing colliders and assets", a.ImportProgress);
            Tick();
            Assert.AreEqual(1, pending.Count);
            StringAssert.Contains("Finishing colliders and assets", a.ImportProgress);
            a.FlushMeshAssets();
            Assert.AreEqual(0, pending.Count);
            Tick();
            Assert.IsFalse((bool)type.GetProperty("InitialImport", flags).GetValue(a));
            Assert.AreEqual("Meshes applied 2 / 2", a.ImportProgress);
            Apply(a, "{\"t\":\"sync\",\"objects\":0}");
            Assert.IsFalse((bool)type.GetProperty("InitialImport", flags).GetValue(a));
        }

        static void ApplyMesh(LiveLinkApplier applier, int id, int level = 0)
        {
            var bin = TwoSubmeshes();
            var description = level == 0 ? "\"t\":\"mesh\"" : "\"t\":\"lodmesh\",\"level\":" + level;
            Apply(applier, "{" + description + ",\"id\":" + id +
                ",\"topology\":42,\"verts\":6,\"bin\":" + bin.Length + "}", bin);
        }

        static void Deform(LiveLinkApplier applier, int id, float y)
        {
            var bytes = new byte[6 * 12];
            float[] x = { 0, 1, 0, 2, 3, 2 };
            for (int i = 0; i < x.Length; ++i)
            {
                System.BitConverter.GetBytes(x[i]).CopyTo(bytes, i * 12);
                System.BitConverter.GetBytes(y + (i % 3 == 2 ? 1f : 0f)).CopyTo(bytes, i * 12 + 4);
            }
            Apply(applier, "{\"t\":\"deform\",\"id\":" + id +
                ",\"topology\":42,\"verts\":6,\"bin\":" + bytes.Length + "}", bytes);
        }

        [TestCase(false)]
        [TestCase(true)]
        public void OrdinaryReconnectPreservesNativeChartUntilGeometryChanges(bool renumber)
        {
            var applier = new LiveLinkApplier();
            MakeObject(applier, 71, "Native chart");
            ApplyMesh(applier, 71);
            var go = applier.Objects[71];
            var filter = go.GetComponent<MeshFilter>();
            var renderer = go.GetComponent<MeshRenderer>();
            var mesh = filter.sharedMesh;
            manualMeshPath = AssetDatabase.GetAssetPath(mesh);
            var maps = LightmapSettings.lightmaps;
            var page = new Texture2D(2, 2);
            try
            {
                if (renumber)
                {
                    var p = mesh.vertices;
                    (p[1], p[2]) = (p[2], p[1]);
                    mesh.vertices = p;
                    mesh.SetTriangles(new[] { 0, 1, 2 }, 0);
                }
                var chart = Enumerable.Range(0, 6).Select(i => new Vector2(i / 8f, 1 - i / 8f)).ToArray();
                mesh.uv2 = chart;
                var originalUV = mesh.uv;
                mesh.uv = Enumerable.Repeat(Vector2.one, 6).ToArray();
                var xyz = mesh.vertices;
                var indices = mesh.triangles;
                LightmapSettings.lightmaps = new[] { new LightmapData { lightmapColor = page } };
                renderer.lightmapIndex = 0;
                var st = new Vector4(.5f, .5f, .25f, .25f);
                renderer.lightmapScaleOffset = st;

                var again = new LiveLinkApplier();
                Apply(again, "{\"t\":\"sync\"}");
                MakeObject(again, 71, "Native chart");
                ApplyMesh(again, 71);
                Apply(again, "{\"t\":\"sync_end\"}");
                Assert.AreSame(mesh, filter.sharedMesh);
                Assert.AreSame(page, LightmapSettings.lightmaps[renderer.lightmapIndex].lightmapColor);
                Assert.AreEqual(st, renderer.lightmapScaleOffset);
                CollectionAssert.AreEqual(chart, mesh.uv2);
                CollectionAssert.AreEqual(xyz, mesh.vertices);
                CollectionAssert.AreEqual(indices, mesh.triangles);
                CollectionAssert.AreEqual(originalUV, mesh.uv);

                Deform(again, 71, 2f);
                Assert.AreEqual(3f, mesh.vertices[renumber ? 1 : 2].y);
                ApplyMesh(again, 71);
                Assert.IsEmpty(mesh.uv2, "A different surface must not keep the old chart.");
            }
            finally
            {
                LightmapSettings.lightmaps = maps;
                Object.DestroyImmediate(page);
            }
        }

        [Test]
        public void SameNamesAndRemotePathsKeepSeparateAssetsAndLeaveReplacedMeshesAlone()
        {
            var applier = new LiveLinkApplier();
            const string remoteName = "../../BlendityManualReplay";
            MakeObject(applier, 71, remoteName);
            MakeObject(applier, 72, remoteName);
            ApplyMesh(applier, 71);
            ApplyMesh(applier, 72);
            var go = applier.Objects[71];
            var filter = go.GetComponent<MeshFilter>();
            var ownedGuid = MeshGuid(filter.sharedMesh);
            Assert.AreNotEqual(ownedGuid, MeshGuid(applier.Objects[72].GetComponent<MeshFilter>().sharedMesh));
            Apply(applier, "{\"t\":\"lod\",\"id\":71,\"screen\":[0.5,0.25],\"ratio\":[1,0.5],\"cull\":false}");
            ApplyMesh(applier, 71, 1);
            var lodGuids = LodMeshGuids(go);
            ApplyMesh(applier, 71, 1);
            CollectionAssert.AreEqual(lodGuids, LodMeshGuids(go));
            Apply(applier, "{\"t\":\"lod\",\"id\":71,\"screen\":[]}");
            Assert.IsNull(go.GetComponent<LODGroup>());
            Assert.NotNull(AssetDatabase.LoadAssetAtPath<Mesh>(AssetDatabase.GUIDToAssetPath(lodGuids[1])));

            var manual = Object.Instantiate(filter.sharedMesh);
            manualMeshPath = AssetDatabase.GenerateUniqueAssetPath("Assets/BlendityManualReplay.asset");
            AssetDatabase.CreateAsset(manual, manualMeshPath);
            var manualVertices = manual.vertices;
            var manualBytes = File.ReadAllBytes(ProjectFile(manualMeshPath));
            var manualGuid = AssetDatabase.AssetPathToGUID(manualMeshPath);
            filter.sharedMesh = manual;
            manual.name = "An unrelated unsaved edit";
            EditorUtility.SetDirty(manual);
            Deform(applier, 71, 3f);
            CollectionAssert.AreEqual(manualVertices, manual.vertices);
            ApplyMesh(applier, 71);
            Assert.AreEqual(ownedGuid, MeshGuid(filter.sharedMesh));
            applier.FlushMeshAssets();
            Assert.AreEqual(manual, AssetDatabase.LoadAssetAtPath<Mesh>(manualMeshPath));
            Assert.AreEqual(manualGuid, AssetDatabase.AssetPathToGUID(manualMeshPath));
            CollectionAssert.AreEqual(manualVertices, manual.vertices);
            CollectionAssert.AreEqual(manualBytes, File.ReadAllBytes(ProjectFile(manualMeshPath)),
                "A scoped flush leaves unrelated dirty assets on disk alone.");

            Apply(applier, "{\"t\":\"delete\",\"id\":71}");
            Assert.IsTrue(go == null);
            Assert.NotNull(AssetDatabase.LoadAssetAtPath<Mesh>(AssetDatabase.GUIDToAssetPath(ownedGuid)));
        }

        [Test]
        public void UnityNamedPartImportsAsInvisibleConvexMesh()
        {
            string path = AssetDatabase.GenerateUniqueAssetPath("Assets/BlendityDoor.obj");
            try
            {
                File.WriteAllText(ProjectFile(path),
                    "o Door\ng Door\nv 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n" +
                    "o Door_part_5_Collider\ng Door_part_5_Collider\nv 0 0 1\nf 1 3 2\nf 1 2 4\nf 1 4 3\nf 2 3 4\n");
                AssetDatabase.ImportAsset(path, ImportAssetOptions.ForceSynchronousImport);
                var model = AssetDatabase.LoadAssetAtPath<GameObject>(path);
                var part = model.GetComponentsInChildren<MeshCollider>(true).Single();
                Assert.IsTrue(part.convex);
                Assert.IsNotNull(part.sharedMesh);
                Assert.IsNull(part.GetComponent<MeshRenderer>());
                Assert.IsNotEmpty(model.GetComponentsInChildren<MeshRenderer>(true));
            }
            finally { AssetDatabase.DeleteAsset(path); }
        }

        const string VolumeHeader = "{\"t\":\"vg1\",\"group\":\"18446744073709551615\",\"seq\":\"";
        const string VolumeBody = "\",\"op\":\"set\",\"name\":\"Hall\",\"enabled\":true,\"priority\":-2," +
            "\"weight\":1,\"distance\":0,\"transition\":0,\"mask\":4294967295,\"actors\":true,\"cameras\":true," +
            "\"listeners\":true,\"color\":[1,0,0,1],\"profiles\":[\"42\"],\"effects\":[{\"id\":\"42\",\"label\":\"Door\"," +
            "\"purpose\":\"trigger\",\"version\":1,\"key\":\"door\",\"fields\":{}}],\"index\":0,\"count\":1,\"members\":[";
        const string VolumePart = "{\"id\":\"9\",\"owner\":\"868\",\"part\":\"1\",\"source\":\"71\",\"enabled\":true,\"shape\":\"part\"}";
        const string VolumeBox = "{\"id\":\"10\",\"owner\":\"868\",\"part\":\"0\",\"source\":\"0\",\"enabled\":true," +
            "\"shape\":\"box\",\"local\":[1,0,0,0,0,1,0,0,0,0,1,0,2,3,4,1],\"half\":[1,2,3]}";

        static BlendityVolumeGroup OnlyGroup()
        {
            return GameObject.Find(LiveLinkApplier.RootName).GetComponentsInChildren<BlendityVolumeGroup>(true).Single();
        }

        [Test]
        public void VolumePersistReopenRefreshAndRetirePreservesLocalBindings()
        {
            var a = new LiveLinkApplier();
            MakeObject(a, 868, "Door");
            string set = SetHeader + "1" + SetBody + Jamb.Replace("false", "true") + "]}";
            Apply(a, set);
            const string first = VolumeHeader + "1" + VolumeBody + VolumePart + "," + VolumeBox + "]}";
            Apply(a, first);
            var group = OnlyGroup();
            Assert.IsFalse(group.Active);
            Assert.AreEqual(2, group.Triggers.Length);
            Assert.AreEqual(new Vector3(2, 3, 4), group.Triggers.Single(c =>
                c.GetComponent<BlendityPart>().Role == "volume").transform.localPosition);
            var local = group.gameObject.AddComponent<AudioSource>();
            var binding = new BlendityVolumeBinding { key = "door", audioSource = local };
            UnityEditor.Events.UnityEventTools.AddVoidPersistentListener(binding.enter, local.Play);
            group.bindings = new[] { binding };
            a.PersistVolumeGroups();
            Assert.IsTrue(group.Active);
            SaveAndReopen();
            group = OnlyGroup();
            Assert.IsTrue(group.persisted && group.Active);
            Assert.AreEqual(BlendityVolumeStatus.Ready, group.GetBindingStatus("42"));
            Assert.AreEqual(2, group.Triggers.Count(c => c && c.GetComponent<BlendityVolumeRelay>()));
            a = new LiveLinkApplier();
            Apply(a, set);
            Assert.IsFalse(group.Active);
            Apply(a, first);
            a.PersistVolumeGroups();
            Assert.AreSame(group, OnlyGroup());
            Assert.AreEqual(2, a.Objects[868].GetComponentsInChildren<BlendityVolumeRelay>().Length);
            Apply(a, SetHeader + "2\",\"op\":\"remove\"}");
            Assert.IsFalse(group.Active);
            Assert.AreEqual(0, group.Triggers.Length);
            Assert.AreEqual("door", group.bindings.Single().key);
            Assert.IsNotNull(group.GetComponent<AudioSource>());
            Assert.AreSame(group.GetComponent<AudioSource>(), group.bindings[0].enter.GetPersistentTarget(0));
            Assert.AreEqual("Play", group.bindings[0].enter.GetPersistentMethodName(0));
        }

        [Test]
        public void VolumeSourceMustMatchAndAllSkipsSolids()
        {
            var a = new LiveLinkApplier();
            MakeObject(a, 868, "Door");
            string trigger = Jamb.Replace("\"1\"", "\"2\"").Replace("false", "true");
            Apply(a, SetHeader + "1" + SetBody + Jamb + "," + trigger + "]}");
            string all = VolumePart.Replace("\"part\":\"1\"", "\"part\":\"0\"").Replace("\"shape\":\"part\"", "\"shape\":\"all\"");
            Apply(a, VolumeHeader + "1" + VolumeBody + all.Replace("\"71\"", "\"72\"") + "]}");
            Assert.IsFalse(a.HasVolumePreview);
            Apply(a, VolumeHeader + "2" + VolumeBody + all + "]}");
            a.PersistVolumeGroups();
            var group = OnlyGroup();
            Assert.AreEqual("2", group.Triggers.Single().GetComponent<BlendityPart>().ColliderId);
            Assert.AreEqual(BlendityVolumeStatus.Unbound, group.GetBindingStatus("42"));
            Apply(a, VolumeHeader + "3" + VolumeBody.Replace("\"enabled\":true", "\"enabled\":false") + all + "]}");
            a.PersistVolumeGroups();
            Assert.IsFalse(group.Active);
            Assert.AreEqual(2, a.Objects[868].GetComponentsInChildren<Collider>().Length);
        }

        [Test]
        public void VolumeMissingComponentsLeaveNoOrphanOnReset()
        {
            var a = new LiveLinkApplier();
            MakeObject(a, 868, "Door");
            const string first = VolumeHeader + "1" + VolumeBody + VolumeBox + "]}";
            Apply(a, first);
            a.PersistVolumeGroups();
            var group = OnlyGroup();
            var holder = group.Triggers.Single().gameObject;
            var manual = holder.AddComponent<AudioSource>();
            Object.DestroyImmediate(group.Triggers.Single());
            a.ResetVolumeGroups();
            Assert.IsTrue(manual && !holder.GetComponent<BlendityPart>());
            Apply(a, first);
            a.PersistVolumeGroups();
            Object.DestroyImmediate(group);
            a = new LiveLinkApplier();
            Apply(a, first);
            Assert.AreEqual(1, a.Objects[868].GetComponentsInChildren<BlendityPart>().Count(p => p.Role == "volume"));
            Assert.IsTrue(manual);
        }

        [Test]
        public void VolumeTransactionsRejectDuplicatesMissingSourceAndStaleSets()
        {
            var a = new LiveLinkApplier();
            MakeObject(a, 868, "Door");
            string chunks = VolumeBody.Replace("\"count\":1", "\"count\":2");
            Apply(a, VolumeHeader + "1" + chunks + VolumeBox + "]}");
            // Advance only the transaction deadline, without delaying the editor test.
            typeof(LiveLinkApplier).GetMethod("ExpireVolumes",
                System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic)
                .Invoke(a, new object[] { double.MaxValue });
            Apply(a, VolumeHeader + "1" + chunks.Replace("\"index\":0", "\"index\":1") +
                VolumeBox.Replace("\"10\"", "\"11\"") + "]}");
            Assert.IsFalse(a.HasVolumePreview);
            a.ResetVolumeGroups();
            Apply(a, VolumeHeader + "1" + chunks + VolumeBox + "]}");
            Assert.IsFalse(a.HasVolumePreview);
            Apply(a, VolumeHeader + "1" + chunks.Replace("\"index\":0", "\"index\":1") +
                VolumeBox.Replace("\"10\"", "\"11\"") + "]}");
            a.PersistVolumeGroups();
            var group = OnlyGroup();
            Assert.IsTrue(group.Active);
            Apply(a, VolumeHeader + "2" + chunks + VolumeBox + "]}");
            Assert.IsFalse(group.Active);
            Apply(a, VolumeHeader + "2" + chunks.Replace("\"index\":0", "\"index\":1") + VolumeBox + "]}");
            Assert.IsFalse(a.HasVolumePreview);
            Apply(a, VolumeHeader + "3" + VolumeBody + VolumePart + "]}");
            Assert.IsFalse(a.HasVolumePreview);
            Apply(a, VolumeHeader + "4\",\"op\":\"unavailable\"}");
            Apply(a, VolumeHeader + "3" + VolumeBody + VolumeBox + "]}");
            Assert.IsFalse(a.HasVolumePreview);
            Assert.AreEqual(0, a.Objects[868].GetComponentsInChildren<Collider>().Length);
        }

        const string SetHeader = "{\"t\":\"colliderSet\",\"v\":2,\"id\":868,\"seq\":\"";
        const string SetBody = "\",\"op\":\"set\",\"source\":\"71\",\"motion\":\"static\",\"parts\":[";
        const string Jamb = "{\"part\":\"1\",\"shape\":\"box\",\"center\":[-0.75,1,0],\"rotation\":[0,0,0,1],\"size\":[0.5,2,0.25],\"material\":\"\",\"layer\":0,\"mask\":4294967295,\"trigger\":false}";
        const string Tetra = "{\"part\":\"5\",\"shape\":\"hull\",\"center\":[0,0,0],\"rotation\":[0,0,0,1]," +
            "\"vertices\":[[0,0,0],[0,0,1],[0,1,0],[-1,0,0]],\"triangles\":[[0,2,1],[0,3,2],[0,1,3],[1,2,3]]," +
            "\"material\":\"\",\"layer\":0,\"mask\":4294967295,\"trigger\":false}";

        [Test]
        public void ColliderSetDefaultMaskUsesProjectRulesWithoutOverridingThem()
        {
            // The disposable replay scene may already have a restricted matrix (e.g. VRChat).
            const int blocked = 5;
            bool wasIgnored = Physics.GetIgnoreLayerCollision(0, blocked);
            try
            {
                if (!wasIgnored) Physics.IgnoreLayerCollision(0, blocked, true);
                var a = new LiveLinkApplier();
                MakeObject(a, 868, "Layer defaults");
                var owner = a.Objects[868];
                Apply(a, SetHeader + "1" + SetBody + Jamb + "]}");
                var box = owner.GetComponentsInChildren<BoxCollider>().Single();
                Assert.IsTrue(box.enabled && box.gameObject.activeInHierarchy);
                Assert.IsFalse(box.isTrigger);
                Assert.AreEqual(0, box.gameObject.layer);
                Assert.AreEqual(0, box.includeLayers.value);
                Assert.AreEqual(0, box.excludeLayers.value);
                Assert.IsTrue(Physics.GetIgnoreLayerCollision(0, blocked));
                Physics.SyncTransforms();
                var center = box.bounds.center;
                Assert.IsTrue(box.Raycast(new Ray(center + Vector3.up * 5, Vector3.down), out _, 10));
                Apply(a, SetHeader + "2" + SetBody + Jamb.Replace("false", "true") + "]}");
                Assert.IsTrue(owner.GetComponentsInChildren<BoxCollider>().Single().isTrigger);
                Apply(a, SetHeader + "3" + SetBody + Jamb.Replace("4294967295", "32") + "]}");
                Assert.IsEmpty(owner.GetComponentsInChildren<BoxCollider>(true));
                Assert.IsTrue(Physics.GetIgnoreLayerCollision(0, blocked));
            }
            finally
            {
                if (!wasIgnored) Physics.IgnoreLayerCollision(0, blocked, false);
            }
        }


        [Test]
        public void LargeCompoundReplacesEveryPartAndRetiresAsOneSet()
        {
            StringAssert.Contains("\"parts\":65535", Encoding.UTF8.GetString(LiveLinkDiscovery.Hello("Unity")));
            var a = new LiveLinkApplier();
            MakeObject(a, 868, "Large");
            var owner = a.Objects[868];
            var ids = Enumerable.Range(1, 156).Select(i => i.ToString()).ToArray();
            var parts = ids.Select(id => Jamb.Replace("\"1\"", "\"" + id + "\""));
            string all = SetHeader + "1" + SetBody + string.Join(",", parts) + "]}";
            Apply(a, all);
            Apply(a, all);
            var link = owner.GetComponent<BlendityLink>();
            CollectionAssert.AreEqual(ids, link.PackedBoxIds);
            Assert.AreEqual(ids.Length, link.PackedBoxes.Length);
            Assert.AreEqual(156, owner.GetComponentsInChildren<BoxCollider>().Length);
            var group = owner.GetComponent<BlendityLink>().ColliderRoot;
            Assert.AreEqual(1, owner.transform.childCount);
            Assert.AreEqual("Colliders", group.name);
            Assert.AreEqual(owner.transform, group.parent);
            Assert.AreEqual(0, group.childCount);
            Assert.IsTrue(owner.GetComponentsInChildren<BoxCollider>().All(c => c.transform == group));
            Assert.IsTrue(link.PackedBoxes.All(c => c.center == new Vector3(0.75f, 1, 0) &&
                c.size == new Vector3(0.5f, 2, 0.25f) && c.enabled && !c.isTrigger));
            Apply(a, SetHeader + "2" + SetBody + Jamb + "]}");
            Assert.AreEqual(1, owner.GetComponentsInChildren<BoxCollider>().Length);
            Apply(a, SetHeader + "3\",\"op\":\"remove\"}");
            Assert.IsEmpty(owner.GetComponentsInChildren<BlendityPart>());
            Assert.AreEqual(0, owner.transform.childCount);
        }

        [Test]
        public void ColliderSetPackedBoxesPreserveManualComponentsAndFallbackForDistinctTransforms()
        {
            var a = new LiveLinkApplier();
            MakeObject(a, 868, "Boxes");
            var owner = a.Objects[868];
            var link = owner.GetComponent<BlendityLink>();
            string right = Jamb.Replace("\"1\"", "\"2\"").Replace("-0.75", "0.75");
            void Send(int seq, string second) => Apply(a, SetHeader + seq + SetBody + Jamb + "," + second + "]}");
            Send(1, right);
            var first = link.ColliderRoot;
            Assert.AreEqual(-0.75f, link.PackedBoxes[1].center.x);
            var manual = first.gameObject.AddComponent<BoxCollider>();
            a = new LiveLinkApplier();
            Apply(a, "{\"t\":\"sync\"}");
            MakeObject(a, 868, "Boxes");
            Send(1, right);
            Apply(a, "{\"t\":\"sync_end\"}");
            Assert.AreEqual(owner, a.Objects[868]);
            Assert.IsTrue(manual);
            Assert.AreEqual(3, owner.GetComponentsInChildren<BoxCollider>().Length);
            Send(2, right.Replace("false", "true"));
            Assert.IsTrue(manual);
            Assert.AreEqual(1, first.GetComponents<BoxCollider>().Length);
            Assert.AreEqual(2, link.ColliderRoot.childCount);
            Assert.AreEqual(1, link.ColliderRoot.GetComponentsInChildren<BoxCollider>().Count(b => b.isTrigger));
            Send(3, right.Replace("[0,0,0,1]", "[0.5,0.5,0.5,0.5]"));
            Assert.AreEqual(2, link.ColliderRoot.childCount);
            Send(4, right.Replace("\"layer\":0", "\"layer\":1"));
            Assert.AreEqual(2, link.ColliderRoot.childCount);
            Assert.AreEqual(1, link.ColliderRoot.GetChild(1).gameObject.layer);
            Send(5, right);
            Assert.AreEqual(2, link.ColliderRoot.GetComponents<BoxCollider>().Length);
            Send(6, right.Replace("0.25", "-0.25"));
            Assert.IsFalse(link.ColliderRoot);
            CollectionAssert.AreEqual(new[]{manual}, owner.GetComponentsInChildren<BoxCollider>(true));
        }

        [Test]
        public void ColliderSetGroupsLegacyAndCurrentPartsWithoutClaimingManualChildren()
        {
            var a = new LiveLinkApplier();
            MakeObject(a, 868, "Grouped");
            var owner = a.Objects[868];
            var manual = new GameObject("Colliders", typeof(BoxCollider));
            manual.transform.SetParent(owner.transform, false);
            var legacy = new GameObject("Flat", typeof(BlendityPart), typeof(BoxCollider));
            legacy.transform.SetParent(owner.transform, false);
            legacy.GetComponent<BlendityPart>().Role = BlendityPart.ColliderRole;
            Apply(a, SetHeader + "1" + SetBody + Jamb + "]}");
            Assert.IsTrue(legacy == null);
            var group = owner.GetComponent<BlendityLink>().ColliderRoot;
            Assert.AreNotEqual(manual.transform, group);
            Assert.AreEqual(1, group.childCount);
            var local = new GameObject("User child");
            local.transform.SetParent(group, false);
            Apply(a, SetHeader + "2" + SetBody + Jamb + "]}");
            Assert.AreEqual(group, owner.GetComponent<BlendityLink>().ColliderRoot);
            Assert.AreEqual(2, group.childCount);
            Apply(a, SetHeader + "3\",\"op\":\"remove\"}");
            Assert.IsTrue(local && manual && manual.GetComponent<BoxCollider>());
            Assert.AreEqual(group, local.transform.parent);
            Assert.AreEqual(1, group.childCount);
        }

        [Test]
        public void ColliderSetRetiresMovedPartsAndPreservesManualContents()
        {
            var a = new LiveLinkApplier();
            MakeObject(a, 868, "Moved");
            MakeObject(a, 869, "Adjacent");
            var owner = a.Objects[868];
            var link = owner.GetComponent<BlendityLink>();
            Apply(a, SetHeader + "1" + SetBody + Jamb + "]}");
            var original = link.ColliderRoot;
            var manual = new GameObject("Manual");
            manual.transform.SetParent(original, false);
            original.localPosition = Vector3.up;
            original.gameObject.SetActive(false);
            Apply(a, SetHeader + "2" + SetBody + Jamb + "]}");
            Assert.AreEqual(original, manual.transform.parent);
            Assert.AreEqual(Vector3.up, original.localPosition);
            Assert.IsFalse(original.gameObject.activeSelf);
            Assert.AreEqual(0, original.GetComponentsInChildren<BoxCollider>(true).Length);
            var next = link.ColliderRoot;
            Assert.AreEqual(Vector3.zero, next.localPosition);
            Assert.AreEqual(1, next.GetComponentsInChildren<BoxCollider>().Length);
            next.SetParent(a.Objects[869].transform, false);
            Apply(a, SetHeader + "3" + SetBody + Jamb + "]}");
            Assert.AreEqual(0, a.Objects[869].GetComponentsInChildren<BoxCollider>(true).Length);
            Assert.AreEqual(owner.transform, link.ColliderRoot.parent);
            Assert.AreEqual(1, owner.GetComponentsInChildren<BoxCollider>(true).Length);
        }

        [Test]
        public void ColliderSetReplacesOneOwnerAndPreservesManualChildrenAcrossReplay()
        {
            var a = new LiveLinkApplier();
            MakeObject(a, 868, "Linked");
            MakeObject(a, 869, "Neighbor");
            var owner = a.Objects[868];
            var manual = new GameObject("Blendity Collider 1", typeof(BoxCollider));
            manual.transform.SetParent(owner.transform, false);
            const string first = SetHeader + "1" + SetBody + Jamb + "]}";
            Apply(a, first.Replace("868", "869"));
            var neighbor = a.Objects[869].GetComponentInChildren<BoxCollider>();
            Apply(a, first);
            var part = owner.GetComponentsInChildren<BlendityPart>().Single();
            Assert.AreEqual(new Vector3(0.75f, 1, 0), part.transform.localPosition);
            Assert.AreEqual(new Vector3(0.5f, 2, 0.25f), part.GetComponent<BoxCollider>().size);
            var extra = part.gameObject.AddComponent<SphereCollider>();
            Apply(a, first);
            Assert.AreEqual(part, owner.GetComponentsInChildren<BlendityPart>().Single());

            const string second = SetHeader + "2" + SetBody + Tetra + "]}";
            Apply(a, second);
            Apply(a, first);
            Assert.IsTrue(part == null);
            Assert.IsTrue(extra != null);
            var hull = owner.GetComponentsInChildren<MeshCollider>().Single();
            Assert.IsTrue(hull.convex);
            var mesh = hull.sharedMesh;
            Assert.AreEqual(Vector3.right, mesh.vertices[3]);
            CollectionAssert.AreEqual(new[] { 0,1,2, 0,2,3, 0,3,1, 1,3,2 }, mesh.triangles);
            Apply(a, SetHeader + "3\",\"op\":\"unavailable\",\"reason\":\"stale\"}");
            Apply(a, second);
            Assert.IsTrue(hull == null && mesh == null);
            Assert.IsEmpty(owner.GetComponentsInChildren<BlendityPart>());
            Apply(a, SetHeader + "4" + SetBody + Jamb + "]}");
            Apply(a, SetHeader + "5\",\"op\":\"remove\"}");
            Assert.IsEmpty(owner.GetComponentsInChildren<BlendityPart>());
            Assert.IsTrue(neighbor != null && manual.GetComponent<BoxCollider>() && extra);
            Assert.AreEqual(owner.transform, manual.transform.parent);

            Apply(a, "{\"t\":\"sync\"}");
            MakeObject(a, 868, "Linked");
            Apply(a, first);
            Apply(a, "{\"t\":\"sync_end\"}");
            Assert.AreEqual(1, owner.GetComponentsInChildren<BlendityPart>().Length);
            Assert.IsTrue(manual && extra);
            Apply(a, second);
            var generated = owner.GetComponentsInChildren<MeshCollider>().Single();
            var reused = manual.AddComponent<MeshCollider>();
            reused.sharedMesh = generated.sharedMesh;
            Apply(a, SetHeader + "3\",\"op\":\"remove\"}");
            Assert.IsTrue(reused && reused.sharedMesh);
            Object.DestroyImmediate(reused.sharedMesh);
        }

        [Test]
        public void ColliderChoicesRetireDisabledRolesAndStayOffOnReconnect()
        {
            var a = new LiveLinkApplier();
            MakeObject(a, 868, "Linked");
            var owner = a.Objects[868];
            string trigger = Jamb.Replace("\"1\"", "\"2\"").Replace("-0.75", "0.75").Replace("false", "true");
            string mixed = SetHeader + "1" + SetBody + Jamb + "," + trigger + "]}";
            const string disabled = "{\"t\":\"object\",\"id\":868,\"kind\":\"mesh\",\"hasCollider\":false}";
            void CheckRoles(bool solid, bool volume)
            {
                var boxes = owner.GetComponentsInChildren<BoxCollider>(true);
                Assert.AreEqual(solid ? 1 : 0, boxes.Count(c => !c.isTrigger));
                Assert.AreEqual(volume ? 1 : 0, boxes.Count(c => c.isTrigger));
                Assert.IsTrue(boxes.All(c => c.enabled && c.gameObject.activeInHierarchy));
            }
            Apply(a, mixed);
            CheckRoles(true, true);
            Apply(a, SetHeader + "2" + SetBody + trigger + "]}");
            CheckRoles(false, true);
            Apply(a, SetHeader + "3" + SetBody + Jamb + "]}");
            CheckRoles(true, false);
            Apply(a, SetHeader + "4\",\"op\":\"remove\"}");
            Apply(a, mixed);
            CheckRoles(false, false);
            Apply(a, mixed.Replace("\"seq\":\"1\"", "\"seq\":\"5\""));
            CheckRoles(true, true);
            Apply(a, disabled);
            CheckRoles(false, false);
            Apply(a, "{\"t\":\"collider\",\"id\":868,\"shape\":\"box\",\"center\":[0,0,0],\"size\":[1,1,1]}");
            CheckRoles(true, false);
            Apply(a, "{\"t\":\"sync\"}");
            Apply(a, disabled);
            Apply(a, "{\"t\":\"sync_end\"}");
            CheckRoles(false, false);
            Apply(a, mixed);
            CheckRoles(true, true);
        }

        [Test]
        public void ColliderSetBindsPhysicsAssetTriggerAndLayerOverrides()
        {
            var a = new LiveLinkApplier();
            MakeObject(a, 868, "Mixed shapes");
#if UNITY_6000_0_OR_NEWER
            var material = new PhysicsMaterial();
#else
            var material = new PhysicMaterial();
#endif
            var path = AssetDatabase.GenerateUniqueAssetPath("Assets/BlendityFixture.asset");
            AssetDatabase.CreateAsset(material, path);
            try
            {
                string sphere = "{\"part\":\"3\",\"shape\":\"sphere\",\"center\":[-1,2,3],\"rotation\":[0,0,0,1],\"radius\":0.25,\"material\":\"" +
                    AssetDatabase.AssetPathToGUID(path) + "\",\"layer\":1,\"mask\":4,\"trigger\":false}";
                const string capsule = "{\"part\":\"4\",\"shape\":\"capsule\",\"center\":[2,1,0],\"rotation\":[0.5,0.5,0.5,0.5],\"radius\":0.25,\"height\":2,\"material\":\"\",\"layer\":2,\"mask\":2,\"trigger\":true}";
                Apply(a, SetHeader + "1" + SetBody + sphere + "," + capsule + "]}");
                var ball = a.Objects[868].GetComponentsInChildren<SphereCollider>().Single();
                Assert.AreEqual(material, ball.sharedMaterial);
                Assert.AreEqual(0.25f, ball.radius);
                Assert.IsFalse(ball.isTrigger);
                Assert.AreEqual(1, ball.gameObject.layer);
                Assert.AreEqual(~4, ball.excludeLayers.value);
                var trigger = a.Objects[868].GetComponentsInChildren<CapsuleCollider>().Single();
                Assert.IsTrue(trigger.isTrigger);
                Assert.AreEqual(2, trigger.gameObject.layer);
                Assert.AreEqual(~2, trigger.excludeLayers.value);
                Assert.AreEqual(1, trigger.direction);
                Assert.AreEqual(2f, trigger.height);
                Assert.AreEqual(new Vector3(-2, 1, 0), trigger.transform.localPosition);
                Assert.AreEqual(Vector3.forward, trigger.transform.localRotation * Vector3.up);
                string key = "fixture_" + System.Guid.NewGuid().ToString("N");
                AssetDatabase.SetLabels(material, new[] { "BlendityCollider-" + key });
                Apply(a, SetHeader + "2" + SetBody + sphere.Replace(AssetDatabase.AssetPathToGUID(path), key) + "]}");
                Assert.AreEqual(material, a.Objects[868].GetComponentInChildren<SphereCollider>().sharedMaterial);
            }
            finally { AssetDatabase.DeleteAsset(path); }
        }

        [Test]
        public void ParentScaleRetiresUnsupportedCompoundAndKeepsSequence()
        {
            var a = new LiveLinkApplier();
            MakeObject(a, 869, "Parent");
            Apply(a, "{\"t\":\"object\",\"kind\":\"mesh\",\"id\":868,\"parent\":869}");
            const string sphere = "{\"part\":\"2\",\"shape\":\"sphere\",\"center\":[0,0,0],\"rotation\":[0,0,0,1],\"radius\":0.5,\"material\":\"\",\"layer\":0,\"mask\":4294967295,\"trigger\":false}";
            const string first = SetHeader + "1" + SetBody + Jamb + "," + sphere + "]}";
            Apply(a, first);
            Assert.AreEqual(2, a.Objects[868].GetComponentsInChildren<Collider>().Length);
            Apply(a, "{\"t\":\"transform\",\"id\":869,\"scale\":[2,1,1]}");
            Apply(a, "{\"t\":\"transform\",\"id\":869,\"scale\":[1,1,1]}");
            Apply(a, first);
            Assert.IsEmpty(a.Objects[868].GetComponentsInChildren<Collider>());
        }

        [Test]
        public void ColliderSetRejectsMalformedReplacementWithoutInstallingItsValidPrefix()
        {
            var a = new LiveLinkApplier();
            MakeObject(a, 868, "Atomic");
            var owner = a.Objects[868];
            const string first = SetHeader + "1" + SetBody + Jamb + "]}";
            Apply(a, first);
            Assert.Throws<System.FormatException>(() => Apply(a, first.Replace("0.75", "0.5")));
            Assert.Throws<System.FormatException>(() => Apply(a, first.Replace("\"id\":868", "\"id\":868,\"id\":869")));
            Assert.AreEqual(1, owner.GetComponentsInChildren<Collider>().Length);
            int seq = 1;
            foreach (string invalid in new[] { Jamb, Tetra.Replace("[0,2,1]", "[0,1,2]"),
                Tetra.Replace("[1,2,3]", "[1,2,4]"), Tetra.Replace("\"material\":\"\"", "\"material\":\"missing\"") })
            {
                Apply(a, SetHeader + (++seq) + SetBody + Jamb + "," + invalid + "]}");
                Assert.IsEmpty(owner.GetComponentsInChildren<Collider>(true));
                Assert.IsEmpty(owner.GetComponentsInChildren<BlendityPart>(true));
            }
        }

        [Test]
        public void CompoundDoorwayReplaysAndRetiresOnlyOwnedCollision()
        {
            var a = new LiveLinkApplier();
            MakeObject(a, 868, "Compound doorway");
            var go = GameObject.Find("Compound doorway");
            var manual = go.AddComponent<SphereCollider>();
            const string header = "{\"t\":\"collider\",\"id\":868,\"shape\":\"none\",\"parts\":[";
            const string left = "{\"part\":\"18446744073709551615\",\"shape\":\"box\",\"center\":[-1,1,0],\"size\":[0.2,2,0.4],\"rotation\":[0,0,0,1],\"radius\":0,\"height\":0}";
            const string right = "{\"part\":\"2\",\"shape\":\"box\",\"center\":[1,1,0],\"size\":[0.2,2,0.4],\"rotation\":[0,0.70710678,0,0.70710678],\"radius\":0,\"height\":0}";
            const string top = "{\"part\":\"3\",\"shape\":\"box\",\"center\":[0,2,0],\"size\":[2,0.2,0.4],\"rotation\":[0,0,0,1],\"radius\":0,\"height\":0}";
            const string snapshot = header + left + "," + right + "," + top + "]}";
            var bank = Enumerable.Range(1, 70).Select(i => top.Replace("\"3\"", "\"" + i + "\""));
            Apply(a, header + string.Join(",", bank) + "]}");
            Assert.AreEqual(70, go.GetComponentsInChildren<BoxCollider>().Length);
            Apply(a, snapshot);
            Apply(a, snapshot);
            var ids = go.GetComponentsInChildren<BlendityPart>().ToDictionary(m => m.ColliderId);
            Assert.AreEqual(3, ids.Count);
            var first = ids["18446744073709551615"];
            Assert.AreEqual(new Vector3(1, 1, 0), first.transform.localPosition);
            Assert.AreEqual(new Vector3(0.2f, 2, 0.4f), first.GetComponent<BoxCollider>().size);
            Assert.AreEqual(Vector3.zero, first.GetComponent<BoxCollider>().center);
            Assert.Less(Vector3.Distance(ids["2"].transform.localRotation * Vector3.forward, Vector3.left), 0.001f);
            Assert.AreEqual(new Vector3(0, 2, 0), ids["3"].transform.localPosition);
            var added = first.gameObject.AddComponent<SphereCollider>();
            foreach (string invalid in new[] { header + left + "," + left + "]}", snapshot.Replace("[0,0,0,1]", "[0,0,0,0]"),
                snapshot.Replace("\"box\"", "\"mesh\""), header + "]}" })
            {
                Apply(a, invalid);
                Assert.AreEqual(0, go.GetComponentsInChildren<BoxCollider>().Length);
                Assert.IsTrue(added != null && manual != null);
                Apply(a, snapshot);
            }
            Apply(a, header + right.Replace("[1,1,0]", "[2,1,0]") + "]}");
            var one = go.GetComponentsInChildren<BlendityPart>().Single();
            Assert.AreEqual("2", one.ColliderId);
            Assert.AreEqual(new Vector3(-2, 1, 0), one.transform.localPosition);
            Assert.IsTrue(added != null && manual != null);
            Apply(a, "{\"t\":\"collider\",\"id\":868,\"shape\":\"none\"}");
            Assert.AreEqual(0, go.GetComponentsInChildren<BoxCollider>().Length);
            Apply(a, snapshot);
            var again = new LiveLinkApplier();
            MakeObject(again, 868, "Compound doorway"); // old peer without presence bit
            Assert.AreEqual(3, go.GetComponentsInChildren<BoxCollider>().Length);
            Apply(again, "{\"t\":\"object\",\"id\":868,\"kind\":\"mesh\",\"hasCollider\":false}");
            Assert.AreEqual(0, go.GetComponentsInChildren<BlendityPart>().Length);
            Assert.AreEqual(0, go.GetComponentsInChildren<BoxCollider>().Length);
            Assert.IsTrue(added != null && manual != null);
            Apply(again, "{\"t\":\"collider\",\"id\":868,\"shape\":\"box\"}");
            var single = go.GetComponentsInChildren<BlendityPart>().Single();
            Object.DestroyImmediate(single.GeneratedCollider);
            var replacement = single.gameObject.AddComponent<BoxCollider>();
            Apply(again, "{\"t\":\"collider\",\"id\":868,\"shape\":\"none\"}");
            Assert.IsTrue(replacement != null);
            Assert.AreEqual(0, go.GetComponentsInChildren<BlendityPart>().Length);
        }

        [UnityTest]
        public IEnumerator VertexEditsStayLiveAndSaveTogetherWithColliderAndSubmeshes()
        {
            var applier = new LiveLinkApplier();
            MakeObject(applier, 73, "Replay collider");
            ApplyMesh(applier, 73);
            Apply(applier, "{\"t\":\"collider\",\"id\":73,\"shape\":\"mesh\"}");
            var mesh = applier.Objects[73].GetComponent<MeshFilter>().sharedMesh;
            var guid = MeshGuid(mesh);
            var path = ProjectFile(AssetDatabase.GUIDToAssetPath(guid));
            applier.FlushMeshAssets();
            var onDisk = File.ReadAllBytes(path);
            for (int y = 1; y <= 3; ++y)
            {
                Deform(applier, 73, y);
                Assert.AreEqual((float)y, mesh.vertices[0].y);
                CollectionAssert.AreEqual(onDisk, File.ReadAllBytes(path), "A streamed vertex update does not save immediately.");
            }
            var deadline = EditorApplication.timeSinceStartup + 10;
            while (File.ReadAllBytes(path).SequenceEqual(onDisk) && EditorApplication.timeSinceStartup < deadline)
            {
                yield return null;
                applier.Settle();
            }
            CollectionAssert.AreNotEqual(onDisk, File.ReadAllBytes(path), "Settling writes the updated vertices.");
            var settled = File.ReadAllBytes(path);
            Deform(applier, 73, 4f);
            CollectionAssert.AreEqual(settled, File.ReadAllBytes(path));
            applier.FlushMeshAssets();
            CollectionAssert.AreNotEqual(settled, File.ReadAllBytes(path), "The disconnect flush writes an unsettled edit.");
            SaveAndReopen();
            var go = GameObject.Find("Replay collider");
            var saved = go.GetComponent<MeshFilter>().sharedMesh;
            Assert.AreEqual(guid, MeshGuid(saved));
            Assert.AreEqual(4f, saved.vertices[0].y);
            Assert.AreEqual(5f, saved.vertices[5].y);
            Assert.AreEqual(2, saved.subMeshCount);
            CollectionAssert.AreEqual(new[] { 0, 2, 1 }, saved.GetTriangles(0));
            CollectionAssert.AreEqual(new[] { 3, 5, 4 }, saved.GetTriangles(1));
            Assert.AreEqual(saved, go.GetComponentInChildren<MeshCollider>().sharedMesh);
        }

        static object Member(object o, string name) { return o.GetType().GetField(name).GetValue(o); }

        static void CheckReplaySdk(System.Type avatar, System.Type world, System.Type bone, System.Type pipeline)
        {
            var args = System.Environment.GetCommandLineArgs();
            int index = System.Array.IndexOf(args, "-blendityReplaySdk");
            if (index < 0) return; // Manual and real SDK runs discover installed types.
            string expected = args[index + 1];
            Assert.AreEqual(expected == "avatar", avatar != null);
            Assert.AreEqual(expected == "avatar", bone != null);
            Assert.AreEqual(expected == "world", world != null);
            Assert.AreEqual(expected != "none", pipeline != null);
        }

        static void CheckAvatar(GameObject rigGo, System.Type descType)
        {
            Assert.NotNull(rigGo.transform.parent, "the rig under the avatar's root");
            var avatarGo = rigGo.transform.parent.gameObject;  // (round 396: the avatar's root - Rig, Face and Arm under one, as VRChat needs)
            Assert.AreEqual("Avatar", avatarGo.name);
            var desc = avatarGo.GetComponent(descType);
            Assert.NotNull(desc);
            Assert.NotNull(avatarGo.GetComponent<Animator>());  // (round 396: the real SDK refuses an avatar without one)
            var view = (Vector3)Member(desc, "ViewPosition");
            // (round 396: in the avatar root's space - the rig is scaled 2, its eyes rest at 1.5 m and 5 cm in its own)
            Assert.That(Vector3.Distance(view, new Vector3(0, 3f, 0.1f)), Is.LessThan(1e-4f), "the view between the eyes: " + view);
            Assert.IsNull(rigGo.GetComponent(descType));
            Assert.AreEqual("VisemeBlendShape", Member(desc, "lipSync").ToString());
            var face = GameObject.Find("Face").GetComponent<SkinnedMeshRenderer>();
            Assert.AreEqual(face, Member(desc, "VisemeSkinnedMesh"));
            var visemes = (string[])Member(desc, "VisemeBlendShapes");
            Assert.AreEqual(15, visemes.Length);
            Assert.AreEqual("vrc.v_aa", visemes[10]);
            Assert.IsTrue((bool)Member(desc, "enableEyeLook"));
            var eyes = Member(desc, "customEyeLookSettings");
            Assert.AreEqual("LeftEye", ((Transform)Member(eyes, "leftEye")).name);
            Assert.AreEqual(face.sharedMesh.GetBlendShapeIndex("vrc.blink_left"), ((int[])Member(eyes, "eyelidsBlendshapes"))[0]);
            var pbType = LiveLinkApplier.FindType(LiveLinkApplier.PhysBoneType);
            // Explicit PhysBones belong to their selected object, with no generated holder.
            Assert.AreEqual(1, rigGo.GetComponents(pbType).Length);
            var pb = rigGo.GetComponent(pbType);
            Assert.AreEqual("Lower", ((Transform)Member(pb, "rootTransform")).name);
            Assert.That((float)Member(pb, "pull"), Is.EqualTo(0.4f).Within(1e-5f));
            Debug.Log("Blendity Live Link: VRChat's Avatar Descriptor and PhysBone set (the SDK's stand-ins)");
        }

        static void AssertManualSdkSetup(LiveLinkApplier a, int id, System.Type descriptor, System.Type pipeline,
                                         System.Type bone, float expectedPull)
        {
            var target = a.Objects[id];
            if (descriptor != null)
            {
                Assert.AreEqual(1, target.GetComponents(descriptor).Length);
                var manual = target.GetComponent(descriptor);
                if (id == 8)
                    Assert.AreEqual(Vector3.up, Member(manual, "ViewPosition"));
                else
                    Assert.AreEqual(a.Objects[11].transform, ((Transform[])Member(manual, "spawns"))[0]);
            }
            Assert.IsNull(target.GetComponent<Animator>());
            if (pipeline != null)
            {
                Assert.AreEqual(1, target.GetComponents(pipeline).Length);
                Assert.AreEqual("user-upload", Member(target.GetComponent(pipeline), "blueprintId"));
            }
            if (bone == null) return;
            var bones = a.Objects[9].GetComponents(bone);
            Assert.AreEqual(2, bones.Length);
            var user = bones.Single(x => !((Behaviour)x).enabled);
            var linked = bones.Single(x => ((Behaviour)x).enabled);
            Assert.AreEqual(0.9f, Member(user, "pull"));
            Assert.AreEqual(expectedPull, Member(linked, "pull"));
            Assert.AreEqual(a.Objects[11].transform, Member(linked, "rootTransform"));
        }

        [Test]
        public void ExplicitRequestsPreserveManualSdkComponentsOnTheSameObject()
        {
            var a = new LiveLinkApplier();
            var world = LiveLinkApplier.FindType(LiveLinkApplier.SceneDescriptorType);
            var descriptor = world ?? LiveLinkApplier.FindType(LiveLinkApplier.AvatarDescriptorType);
            var pipeline = LiveLinkApplier.FindType(LiveLinkApplier.PipelineManagerType);
            var bone = world == null ? LiveLinkApplier.FindType(LiveLinkApplier.PhysBoneType) : null;
            int id = world == null ? 8 : 7;
            MakeObject(a, id, "Manual SDK setup");
            MakeObject(a, 9, "Rig");
            MakeObject(a, 11, "Lower");
            var target = a.Objects[id];
            if (descriptor != null)
            {
                var manual = target.AddComponent(descriptor);
                if (world == null)
                    descriptor.GetField("ViewPosition").SetValue(manual, Vector3.up);
                else
                    descriptor.GetField("spawns").SetValue(manual, new[] { a.Objects[11].transform });
            }
            if (pipeline != null)
            {
                var manager = target.GetComponent(pipeline) ?? target.AddComponent(pipeline);
                pipeline.GetField("blueprintId").SetValue(manager, "user-upload");
            }
            if (bone != null)
            {
                var manual = a.Objects[9].AddComponent(bone);
                ((Behaviour)manual).enabled = false;
                bone.GetField("pull").SetValue(manual, 0.9f);
            }
            var pkg = UnityEditor.PackageManager.PackageInfo.FindForAssembly(typeof(LiveLinkApplier).Assembly);
            var path = Path.Combine(pkg.resolvedPath, "..", "SdkCheck", world == null ? "ExplicitAvatar.json" : "ExplicitWorld.json");
            var frames = ((List<object>)MiniJson.Parse(File.ReadAllText(path))).Cast<Dictionary<string, object>>().ToArray();
            var settings = frames[0].GetList("components").Cast<Dictionary<string, object>>();
            settings.Single(x => x.GetString("kind") == "pipeline")["blueprintId"] = "requested-upload";
            foreach (var frame in frames)
            {
                a.Apply(new LiveLinkMessage { Json = frame });
                a.Apply(new LiveLinkMessage { Json = frame });
            }
            AssertManualSdkSetup(a, id, descriptor, pipeline, bone, 0.4f);
            var before = a.Objects[9].GetComponents<Component>();
            a = new LiveLinkApplier();
            foreach (var frame in frames)
                a.Apply(new LiveLinkMessage { Json = frame });
            CollectionAssert.AreEqual(before, a.Objects[9].GetComponents<Component>());
            AssertManualSdkSetup(a, id, descriptor, pipeline, bone, 0.4f);
            SaveAndReopen();
            a = new LiveLinkApplier();
            if (bone != null)
                ((Dictionary<string, object>)frames[1].GetList("components")[0])["pull"] = 0.6;
            foreach (var frame in frames)
                a.Apply(new LiveLinkMessage { Json = frame });
            AssertManualSdkSetup(a, id, descriptor, pipeline, bone, 0.6f);
        }

        [UnityTest]
        public IEnumerator RecordedSessionLeavesTheScene()
        {
            string path = FixturePath();
            if (!File.Exists(path))
                Assert.Ignore("No recorded session at " + path + " (add the package from the Blendity repository)");
            // The preceding real SDK run may already own the recorded clip's ordinary path.
            wavePath = LiveLinkApplier.ClipFolder + "/livelink_wave_" + System.Guid.NewGuid().ToString("N") + ".anim";
            var data = File.ReadAllBytes(path);
            var s = new LiveLinkStream();
            s.Feed(data, data.Length);
            var a = new LiveLinkApplier();
            int n = 0;
            long armId = 0, boxId = 0;
            byte[] armMesh = null, armPosed = null;  // (round 378: the Arm at rest, and posed as Blendity deformed it for the recorder)
            LiveLinkMessage armMeshMessage = null;
            LiveLinkMessage boxMeshMessage = null;
            for (var m = s.Next(); m != null; m = s.Next(), n++)
            {
                if (m.Type == "object" && m.Json.GetString("name") == "Arm")
                    armId = m.Json.GetId("id");
                if (m.Type == "object" && m.Json.GetString("name") == "Box")
                    boxId = m.Json.GetId("id");
                if (m.Type == "mesh" && armId != 0 && m.Json.GetId("id") == armId)
                {
                    armMesh = m.Bin;
                    armMeshMessage = m;
                }
                if (m.Type == "deform" && armId != 0 && m.Json.GetId("id") == armId)
                    armPosed = m.Bin;
                if (m.Type == "mesh" && boxId != 0 && m.Json.GetId("id") == boxId)
                    boxMeshMessage = m;
                if (m.Type == "clip")
                    m.Json["asset"] = Path.GetFileName(wavePath);
                a.Apply(m);
            }
            a.FlushMeshAssets();
            Assert.Greater(n, 20);
            Assert.AreEqual(0, s.PendingBytes);
            var box = GameObject.Find("Box");
            Assert.NotNull(box);
            Assert.That(Vector3.Distance(box.transform.localPosition, new Vector3(1, 2, 3)), Is.LessThan(1e-5f));
            var mesh = box.GetComponent<MeshFilter>().sharedMesh;
            Assert.AreEqual(36, mesh.triangles.Length);  // (12 triangles)
            var boxGuid = MeshGuid(mesh);
            var boxVertices = mesh.vertices;
            var boxTriangles = mesh.triangles;
            var mat = box.GetComponent<MeshRenderer>().sharedMaterial;
            Assert.AreEqual("Cel", mat.name);
            // Round 377: the Base Map from its PNG bytes (a 4x4 checker), the colour made gamma.
            var baseMap = mat.GetTexture("_MainTex") as Texture2D;
            Assert.NotNull(baseMap);
            Assert.AreEqual(4, baseMap.width);
            Assert.That(mat.GetColor("_Color").r, Is.EqualTo(Mathf.LinearToGammaSpace(0.9f)).Within(1e-3f));
            Assert.NotNull(box.GetComponent<BlendityToon>());
            Assert.IsNull(GameObject.Find("Sphere"));
            // Round 378: the Arm skinned on the rig's bones, its Smile a blend shape at 25.
            var arm = GameObject.Find("Arm").GetComponent<SkinnedMeshRenderer>();
            Assert.NotNull(arm);
            Assert.AreEqual(5, arm.bones.Length);  // (the rig, Upper, Lower and since round 381 its eyes)
            Assert.AreEqual("Upper", arm.bones[1].name);
            Assert.AreEqual(1, arm.sharedMesh.blendShapeCount);
            Assert.That(arm.GetBlendShapeWeight(0), Is.EqualTo(25f).Within(1e-3f));
            Assert.AreEqual(arm.sharedMesh.vertexCount, arm.sharedMesh.boneWeights.Length);
            var armGuid = MeshGuid(arm.sharedMesh);
            var armBinds = arm.sharedMesh.bindposes;
            var armWeights = arm.sharedMesh.boneWeights;
            // ...and Unity's skinning puts every vertex where Blendity's did (the turned bone, the smile at 25).
            var rest = GlbReader.ReadMesh(armMesh);
            var baked = new Mesh();
            arm.BakeMesh(baked, true);
            var bv = baked.vertices;
            float worst = 0f;
            for (int i = 0; i < bv.Length; i++)
            {
                int v = rest.VertexOf[i] * 12;
                var want = new Vector3(-System.BitConverter.ToSingle(armPosed, v), System.BitConverter.ToSingle(armPosed, v + 4), System.BitConverter.ToSingle(armPosed, v + 8));
                worst = Mathf.Max(worst, Vector3.Distance(bv[i], want));
            }
            Debug.Log("Blendity Live Link: the skinned Arm against Blendity's posed vertices, at most " + worst + " m apart");
            Assert.That(worst, Is.LessThan(1e-3f));
            var lower = GameObject.Find("Lower");
            Assert.That(Quaternion.Angle(lower.transform.localRotation, Quaternion.identity), Is.EqualTo(30f).Within(1e-3f));
            // Round 380: the crate's LOD Group (its renderer down to 0.5 of the view's height, Crate_LOD1 to 0.25, Crate_LOD2
            // to nothing - Blendity's lod_level) and its Box Collider, 1 x 2 x 1, 0.1 m off centre in X.
            var crate = GameObject.Find("Crate");
            var group = crate.GetComponent<LODGroup>();
            Assert.NotNull(group);
            var lods = group.GetLODs();
            Assert.AreEqual(3, lods.Length);
            Assert.AreEqual(crate.GetComponent<MeshRenderer>(), lods[0].renderers[0]);
            Assert.AreEqual("Crate_LOD2", lods[2].renderers[0].name);
            Assert.NotNull(lods[2].renderers[0].GetComponent<MeshFilter>().sharedMesh);
            var crateGuids = LodMeshGuids(crate);
            CollectionAssert.AllItemsAreUnique(crateGuids);
            Assert.That(lods[0].screenRelativeTransitionHeight, Is.EqualTo(0.5f).Within(1e-5f));
            Assert.That(lods[1].screenRelativeTransitionHeight, Is.EqualTo(0.25f).Within(1e-5f));
            Assert.That(lods[2].screenRelativeTransitionHeight, Is.EqualTo(0f).Within(1e-5f));
            var crateBox = crate.GetComponentInChildren<BoxCollider>();  // (on the bridge's own child: the user's colliders are left alone)
            Assert.NotNull(crateBox);
            Assert.That(Vector3.Distance(crateBox.center, new Vector3(0.1f, 0, 0)), Is.LessThan(1e-5f));
            Assert.That(Vector3.Distance(crateBox.size, new Vector3(1, 2, 1)), Is.LessThan(1e-5f));
            Assert.IsTrue(GameObjectUtility.GetStaticEditorFlags(box).HasFlag(StaticEditorFlags.ContributeGI));
            var rigGo = GameObject.Find("Rig");
            var avatar = rigGo.transform.parent.gameObject;
            var descType = LiveLinkApplier.FindType(LiveLinkApplier.AvatarDescriptorType);
            var sceneType = LiveLinkApplier.FindType(LiveLinkApplier.SceneDescriptorType);
            var boneType = LiveLinkApplier.FindType(LiveLinkApplier.PhysBoneType);
            var pipeline = LiveLinkApplier.FindType(LiveLinkApplier.PipelineManagerType);
            CheckReplaySdk(descType, sceneType, boneType, pipeline);
            var linked = GameObject.Find(LiveLinkApplier.RootName);
            Assert.IsNull(avatar.GetComponent<Animator>());
            Assert.IsNull(rigGo.transform.Find(LiveLinkApplier.PhysBonesName));
            foreach (var type in new[] { descType, sceneType, boneType, pipeline })
                if (type != null)
                    Assert.IsEmpty(linked.GetComponentsInChildren(type, true), "Ordinary sync created " + type);

            // Replay explicit native components twice. A missing SDK must also tolerate these frames.
            var pkg = UnityEditor.PackageManager.PackageInfo.FindForAssembly(typeof(LiveLinkApplier).Assembly);
            string fixture = sceneType != null ? "ExplicitWorld.json" : "ExplicitAvatar.json";
            var frames = (List<object>)MiniJson.Parse(File.ReadAllText(Path.Combine(pkg.resolvedPath, "..", "SdkCheck", fixture)));
            var target = sceneType != null ? box : avatar;
            // The SDK itself can add dependencies. In stand-in projects isolate what the bridge adds.
            Component userPipeline = null;
            if (System.Array.IndexOf(System.Environment.GetCommandLineArgs(), "-blendityReplaySdk") >= 0)
            {
                var descriptor = new Dictionary<string, object>((Dictionary<string, object>)frames[0]);
                descriptor["components"] = new List<object> { descriptor.GetList("components")[0] };
                a.Apply(new LiveLinkMessage { Json = descriptor });
                if (pipeline != null)
                {
                    Assert.IsNull(target.GetComponent(pipeline));
                    userPipeline = target.AddComponent(pipeline);
                    pipeline.GetField("blueprintId").SetValue(userPipeline, "user-upload");
                }
            }
            foreach (var item in frames)
            {
                var frame = new LiveLinkMessage { Json = (Dictionary<string, object>)item };
                a.Apply(frame);
                a.Apply(frame);
            }
            if (sceneType != null)
            {
                Assert.AreEqual(1, linked.GetComponentsInChildren(sceneType, true).Length);
                Assert.AreEqual(box.transform, ((Transform[])Member(box.GetComponent(sceneType), "spawns"))[0]);
            }
            else if (descType != null)
                CheckAvatar(rigGo, descType);
            else
                Assert.IsNull(avatar.GetComponent<Animator>());
            if (pipeline != null)
                Assert.AreEqual(1, target.GetComponents(pipeline).Length);
            var selected = new[] { descType, sceneType, boneType, pipeline }.Where(t => t != null)
                .SelectMany(t => linked.GetComponentsInChildren(t, true)).ToArray();
            a.Apply(new LiveLinkMessage { Json = new Dictionary<string, object>
                { { "t", "vrccomponents" }, { "id", ((Dictionary<string, object>)frames[0])["id"] }, { "none", true } } });
            // Keep a separate engine-authored component and an artist edit across a full reconnect.
            var manual = boneType != null ? box.AddComponent(boneType) : null;
            if (manual != null)
                ((Behaviour)manual).enabled = false;
            if (descType != null && sceneType == null)
                descType.GetField("ViewPosition").SetValue(avatar.GetComponent(descType), Vector3.up);
            // Round 379: the rig's "Wave" an AnimationClip asset; sampled at frame 30 it poses Upper as Blendity did last.
            var rig = GameObject.Find("Rig");
            var upper = GameObject.Find("Upper").transform;
            AnimationClip wave;
            Assert.IsTrue(a.Clips.TryGetValue(rig.GetComponent<BlendityLink>().Id, out wave) && wave != null);
            Assert.AreEqual(wavePath, AssetDatabase.GetAssetPath(wave));
            Vector3 wantP = upper.localPosition;
            Quaternion wantR = upper.localRotation;
            upper.localPosition = Vector3.zero;
            upper.localRotation = Quaternion.identity;
            wave.SampleAnimation(rig, 30f / wave.frameRate);
            float clipOff = Vector3.Distance(upper.localPosition, wantP), clipTurn = Quaternion.Angle(upper.localRotation, wantR);
            Debug.Log("Blendity Live Link: Wave at frame 30 against Blendity's pose, " + clipOff + " m and " + clipTurn + " degrees apart");
            Assert.That(clipOff, Is.LessThan(1e-4f));
            Assert.That(clipTurn, Is.LessThan(0.05f));
            // ...a quarter of the way between frames 30 and 31, a quarter of the way between their poses (straight, not eased).
            var t30 = upper.localPosition;
            wave.SampleAnimation(rig, 31f / wave.frameRate);
            var t31 = upper.localPosition;
            wave.SampleAnimation(rig, 30.25f / wave.frameRate);
            Assert.That(Vector3.Distance(upper.localPosition, Vector3.Lerp(t30, t31, 0.25f)), Is.LessThan(1e-5f));
            // A second session (a reconnect) keeps the one asset.
            var again = new LiveLinkApplier();
            var waveGuid = AssetDatabase.AssetPathToGUID(wavePath);
            Assert.IsNotEmpty(waveGuid);
            var s2 = new LiveLinkStream();
            s2.Feed(data, data.Length);
            for (var m = s2.Next(); m != null; m = s2.Next())
            {
                if (m.Type == "clip")
                    m.Json["asset"] = Path.GetFileName(wavePath);
                again.Apply(m);
            }
            again.FlushMeshAssets();
            foreach (var component in selected)
                Assert.IsTrue(component != null, "A selected VRChat component was replaced on reconnect.");
            if (pipeline != null)
                Assert.AreEqual(1, linked.GetComponentsInChildren(pipeline, true).Length);
            if (sceneType != null)
                Assert.AreEqual(1, linked.GetComponentsInChildren(sceneType, true).Length);
            if (!ReferenceEquals(userPipeline, null))
            {
                Assert.IsTrue(userPipeline != null);
                Assert.AreEqual("user-upload", Member(userPipeline, "blueprintId"));
            }
            if (boneType != null)
            {
                Assert.IsTrue(manual != null);
                Assert.IsFalse(((Behaviour)manual).enabled);
            }
            if (descType != null && sceneType == null)
                Assert.AreEqual(Vector3.up, Member(avatar.GetComponent(descType), "ViewPosition"));
            Assert.AreEqual(boxGuid, MeshGuid(box.GetComponent<MeshFilter>().sharedMesh));
            Assert.AreEqual(armGuid, MeshGuid(arm.sharedMesh));
            CollectionAssert.AreEqual(crateGuids, LodMeshGuids(crate));
            var replayedWave = again.Clips[rig.GetComponent<BlendityLink>().Id];
            Assert.AreEqual(waveGuid, AssetDatabase.AssetPathToGUID(AssetDatabase.GetAssetPath(replayedWave)));
            // Round 376: the look - a gradient with fog 5-40 m, half a stop up, Bloom 0.8 and a Vignette.
            Assert.IsTrue(RenderSettings.fog);
            Assert.AreEqual(UnityEngine.Rendering.AmbientMode.Trilight, RenderSettings.ambientMode);
            Assert.That(RenderSettings.fogStartDistance, Is.EqualTo(5f).Within(1e-4f));
            Assert.That(RenderSettings.fogEndDistance, Is.EqualTo(40f).Within(1e-4f));
            Assert.That(RenderSettings.ambientSkyColor.b, Is.EqualTo(Mathf.LinearToGammaSpace(0.8f)).Within(1e-4f));  // (linear sent, gamma kept)
            var look = GameObject.Find(LiveLinkApplier.LookName).GetComponent<BlendityLook>();
            Assert.That(look.Exposure, Is.EqualTo(0.5f).Within(1e-5f));
            StringAssert.Contains("Bloom", look.Filters);
            StringAssert.Contains("Vignette", look.Filters);
            Assert.IsTrue(look.HasSceneLighting);
            look.RestoreSceneLighting();  // (the scene's own lighting back: no fog before the session)
            Assert.IsFalse(RenderSettings.fog);
#if BLENDITY_URP
            var profile = look.GetComponent<UnityEngine.Rendering.Volume>().sharedProfile;
            UnityEngine.Rendering.Universal.Bloom bloom;
            Assert.IsTrue(profile.TryGet(out bloom) && bloom.active);
            Assert.That(bloom.intensity.value, Is.EqualTo(0.8f).Within(1e-5f));
            UnityEngine.Rendering.Universal.ColorAdjustments color;
            Assert.IsTrue(profile.TryGet(out color));
            Assert.That(color.postExposure.value, Is.EqualTo(0.5f).Within(1e-5f));
            Debug.Log("Blendity Live Link: the URP Volume checked (Bloom, exposure)");
#endif
            // UdonSharp defers setup of the backing behaviour until delayCall.
            // Let it finish while its target still exists, including after reload.
            yield return null;
            SaveAndReopen();
            yield return null;
            var savedBox = GameObject.Find("Box").GetComponent<MeshFilter>().sharedMesh;
            Assert.AreEqual(boxGuid, MeshGuid(savedBox));
            CollectionAssert.AreEqual(boxVertices, savedBox.vertices);
            CollectionAssert.AreEqual(boxTriangles, savedBox.triangles);
            var savedArm = GameObject.Find("Arm").GetComponent<SkinnedMeshRenderer>();
            Assert.AreEqual(armGuid, MeshGuid(savedArm.sharedMesh));
            CollectionAssert.AreEqual(armBinds, savedArm.sharedMesh.bindposes);
            CollectionAssert.AreEqual(armWeights, savedArm.sharedMesh.boneWeights);
            Assert.AreEqual("Upper", savedArm.bones[1].name);
            Assert.AreEqual("Smile", savedArm.sharedMesh.GetBlendShapeName(0));
            Assert.That(savedArm.GetBlendShapeWeight(0), Is.EqualTo(25f).Within(1e-3f));
            CollectionAssert.AreEqual(crateGuids, LodMeshGuids(GameObject.Find("Crate")));
            Assert.NotNull(boxMeshMessage);
            var reopened = new LiveLinkApplier();
            reopened.Apply(boxMeshMessage);
            Assert.AreEqual(boxGuid, MeshGuid(GameObject.Find("Box").GetComponent<MeshFilter>().sharedMesh));
            var armObject = savedArm.gameObject;
            reopened.Apply(MeshFor(boxMeshMessage, armId));
            Assert.IsNull(armObject.GetComponent<SkinnedMeshRenderer>());
            Assert.AreEqual(armGuid, MeshGuid(armObject.GetComponent<MeshFilter>().sharedMesh));
            Assert.NotNull(armMeshMessage);
            reopened.Apply(armMeshMessage);
            Assert.IsNull(armObject.GetComponent<MeshFilter>());
            Assert.AreEqual(armGuid, MeshGuid(armObject.GetComponent<SkinnedMeshRenderer>().sharedMesh));
            reopened.FlushMeshAssets();
        }

        [Test]
        public void NewMeshRegistrationsReuseSlotsAndRecheckChangedCatalogRows()
        {
            const System.Reflection.BindingFlags flags =
                System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic;
            var a = new LiveLinkApplier();
            var type = typeof(LiveLinkApplier);
            var rowType = type.GetNestedType("NativeMesh", System.Reflection.BindingFlags.NonPublic);
            var register = type.GetMethod("RegisterMesh", flags);
            var lookup = type.GetField("registration", flags);
            string journal = "Blendity.Test." + System.Guid.NewGuid().ToString("N") + ".";
            string index = journal + "nativeMeshes";
            string intentKey = journal + "meshReplacement";
            type.GetField("journal", flags).SetValue(a, journal);
            var assets = new List<string>();
            var keys = new List<string>();
            string Register(long owner, int level, bool reject = false, System.Action<string> observe = null)
            {
                string stem = System.Guid.NewGuid().ToString("N");
                string path = MeshFolder + stem + ".asset";
                AssetDatabase.CreateAsset(new Mesh { name = stem }, path);
                assets.Add(path);
                string guid = AssetDatabase.AssetPathToGUID(path);
                string key = journal + "mesh." + guid;
                keys.Add(key);
                var row = System.Activator.CreateInstance(rowType, true);
                rowType.GetField("owner").SetValue(row, owner);
                rowType.GetField("level").SetValue(row, level);
                rowType.GetField("scope").SetValue(row, journal);
                rowType.GetField("token").SetValue(row, stem);
                rowType.GetField("fileStem").SetValue(row, stem);
                if (observe != null)
                {
                    var entry = type.GetMethod("RegisterMeshEntry", flags);
                    var error = Assert.Throws<System.Reflection.TargetInvocationException>(
                        () => entry.Invoke(a, new object[] { row, guid, observe }));
                    Assert.IsInstanceOf<IOException>(error.InnerException);
                    Assert.IsNull(lookup.GetValue(a));
                    Assert.IsFalse(EditorPrefs.HasKey(key));
                }
                else if (!reject) register.Invoke(a, new object[] { row, guid });
                else
                {
                    var error = Assert.Throws<System.Reflection.TargetInvocationException>(
                        () => register.Invoke(a, new object[] { row, guid }));
                    Assert.IsInstanceOf<IOException>(error.InnerException);
                    Assert.IsNull(lookup.GetValue(a));
                    Assert.IsFalse(EditorPrefs.HasKey(key));
                }
                return key;
            }

            try
            {
                var ensure = type.GetMethod("EnsureAssetFolder",
                    System.Reflection.BindingFlags.Static | System.Reflection.BindingFlags.NonPublic);
                ensure.Invoke(null, new object[] { "Assets", "Blendity Live Link" });
                ensure.Invoke(null, new object[] { "Assets/Blendity Live Link", "Meshes" });
                string first = Register(1, 0);
                var cached = lookup.GetValue(a);
                Assert.NotNull(cached);
                string other = Register(1, 1);
                Assert.AreSame(cached, lookup.GetValue(a));
                string untouched = EditorPrefs.GetString(other);
                string original = EditorPrefs.GetString(first);
                EditorPrefs.SetString(first, original.Replace("\"owner\":1", "\"owner\":2"));
                Register(2, 0);
                StringAssert.Contains("\"superseded\":true", EditorPrefs.GetString(first));
                StringAssert.Contains("\"owner\":2", EditorPrefs.GetString(first));
                Assert.AreEqual(untouched, EditorPrefs.GetString(other));
                EditorPrefs.SetString(other, untouched.Replace("\"owner\":1", "\"owner\":2")
                    .Replace("\"level\":1", "\"level\":0"));
                Register(2, 0, true);
                EditorPrefs.SetString(other, untouched);
                Register(1, 0);
                string valid = EditorPrefs.GetString(index);
                EditorPrefs.SetString(index, valid.Split(',')[0]);
                Register(3, 0, true);
                EditorPrefs.SetString(index, valid + "," + valid.Split(',')[0]);
                Register(3, 0, true);
                EditorPrefs.SetString(index, valid);
                Register(3, 0);
                EditorPrefs.DeleteKey(other);
                Register(1, 1, true);
                EditorPrefs.SetString(other, untouched);
                Register(4, 0);
                Assert.AreEqual(untouched, EditorPrefs.GetString(other));
                cached = lookup.GetValue(a);
                type.GetMethod("InvalidateCatalog", flags).Invoke(a, null);
                Assert.IsNull(lookup.GetValue(a));
                Register(5, 0);
                Assert.AreNotSame(cached, lookup.GetValue(a));

                // A new socket or pairing must start with a fresh inventory even
                // when the stored GUID list and the owner/level slots match.
                var receiver = type.GetField("receiver", flags).GetValue(a);
                cached = lookup.GetValue(a);
                receiver.GetType().GetField("Session").SetValue(receiver, "next-session");
                Register(6, 0);
                Assert.AreNotSame(cached, lookup.GetValue(a));
                cached = lookup.GetValue(a);
                var scope = type.GetField("scope", flags);
                scope.SetValue(a, System.Activator.CreateInstance(scope.FieldType, "project/branch/scene", receiver));
                Register(7, 0);
                Assert.AreNotSame(cached, lookup.GetValue(a));

                // Simulate an interrupted append followed by a reconnect. The
                // existing row must block a duplicate GUID before supersession.
                valid = EditorPrefs.GetString(index);
                string pending = Register(8, 0);
                string pendingJson = EditorPrefs.GetString(pending);
                var row = JsonUtility.FromJson(pendingJson, rowType);
                string guid = (string)rowType.GetField("guid").GetValue(row);
                EditorPrefs.SetString(index, valid);
                type.GetMethod("InvalidateCatalog", flags).Invoke(a, null);
                Register(9, 0);
                string beforeRetry = EditorPrefs.GetString(index);
                var failure = Assert.Throws<System.Reflection.TargetInvocationException>(
                    () => register.Invoke(a, new object[] { row, guid }));
                Assert.IsInstanceOf<IOException>(failure.InnerException);
                Assert.IsNull(lookup.GetValue(a));
                Assert.AreEqual(beforeRetry, EditorPrefs.GetString(index));
                Assert.AreEqual(pendingJson, EditorPrefs.GetString(pending));
                Assert.AreEqual(untouched, EditorPrefs.GetString(other));
                Register(8, 0);
                Assert.AreEqual(pendingJson, EditorPrefs.GetString(pending));

                // An invalid digest in the target slot must block replacement
                // even when the index is intact and the slot was just validated.
                valid = EditorPrefs.GetString(index);
                var target = type.GetMethod("ReadMesh", flags).Invoke(a, new object[] { valid.Split(',').Last() });
                Assert.IsNull(lookup.GetValue(a), "A standalone ownership read ends the registration run.");
                rowType.GetField("data").SetValue(target, "invalid");
                string targetKey = journal + "mesh." + valid.Split(',').Last();
                string savedTarget = EditorPrefs.GetString(targetKey);
                string corrupt = JsonUtility.ToJson(target);
                EditorPrefs.SetString(targetKey, corrupt);
                Register(8, 0, true);
                Assert.AreEqual(corrupt, EditorPrefs.GetString(targetKey));
                Assert.AreEqual(valid, EditorPrefs.GetString(index));
                EditorPrefs.SetString(targetKey, savedTarget);
                EditorPrefs.SetString(index, valid + ",invalid");
                Register(8, 0, true);
                Assert.AreEqual(savedTarget, EditorPrefs.GetString(targetKey));
                EditorPrefs.SetString(index, valid);
                Register(8, 0);
                StringAssert.Contains("\"superseded\":true", EditorPrefs.GetString(targetKey));
                Assert.AreEqual(untouched, EditorPrefs.GetString(other));

                // Fail after each persisted write, including publication of
                // the index. A fresh receiver must still see the original slot.
                valid = EditorPrefs.GetString(index);
                string predecessor = keys.Last();
                string before = EditorPrefs.GetString(predecessor) + " ";
                EditorPrefs.SetString(predecessor, before);
                IList Reopen()
                {
                    var reopened = new LiveLinkApplier();
                    type.GetField("journal", flags).SetValue(reopened, journal);
                    return (IList)type.GetMethod("NativeInventory", flags).Invoke(reopened, null);
                }
                string ActiveKey(IList inventory)
                {
                    var active = inventory.Cast<object>().Single(x =>
                        (long)rowType.GetField("owner").GetValue(x) == 8 &&
                        !(bool)rowType.GetField("superseded").GetValue(x));
                    return journal + "mesh." + rowType.GetField("guid").GetValue(active);
                }
                for (int stage = 1; stage <= 3; ++stage)
                {
                    int writes = 0;
                    string intent = null, savedOld = null, savedNew = null, savedIndex = null;
                    Register(8, 0, observe: key =>
                    {
                        if (++writes != stage) return;
                        intent = EditorPrefs.GetString(intentKey);
                        savedOld = EditorPrefs.GetString(predecessor);
                        savedNew = EditorPrefs.GetString(keys.Last());
                        savedIndex = EditorPrefs.GetString(index);
                        throw new IOException("Interrupted mesh registration.");
                    });
                    Assert.AreEqual(stage, writes);
                    Assert.AreEqual(valid, EditorPrefs.GetString(index));
                    Assert.AreEqual(before, EditorPrefs.GetString(predecessor));
                    Assert.AreEqual(untouched, EditorPrefs.GetString(other));
                    Assert.IsFalse(EditorPrefs.HasKey(intentKey));
                    Assert.AreEqual(predecessor, ActiveKey(Reopen()));

                    // Recreate the persisted state before catch ran. The index
                    // is the publication point for a receiver after a restart.
                    Assert.IsNotEmpty(intent);
                    string successor = keys.Last();
                    EditorPrefs.SetString(intentKey, intent);
                    EditorPrefs.SetString(predecessor, savedOld);
                    if (stage >= 2) EditorPrefs.SetString(successor, savedNew);
                    EditorPrefs.SetString(index, savedIndex);
                    if (stage == 2)
                    {
                        EditorPrefs.SetString(successor, savedNew + " ");
                        Assert.Throws<System.Reflection.TargetInvocationException>(() => Reopen());
                        Assert.AreEqual(savedNew + " ", EditorPrefs.GetString(successor));
                        Assert.AreEqual(savedOld, EditorPrefs.GetString(predecessor));
                        EditorPrefs.SetString(successor, savedNew);
                        EditorPrefs.SetString(index, valid + ",foreign");
                        Assert.Throws<System.Reflection.TargetInvocationException>(() => Reopen());
                        Assert.AreEqual(valid + ",foreign", EditorPrefs.GetString(index));
                        Assert.AreEqual(savedNew, EditorPrefs.GetString(successor));
                        Assert.AreEqual(savedOld, EditorPrefs.GetString(predecessor));
                        EditorPrefs.SetString(index, valid);
                    }
                    Assert.AreEqual(stage == 3 ? successor : predecessor, ActiveKey(Reopen()));
                    Assert.IsFalse(EditorPrefs.HasKey(intentKey));
                    Assert.AreEqual(stage == 3 ? savedIndex : valid, EditorPrefs.GetString(index));
                    Assert.AreEqual(stage == 3 ? savedOld : before, EditorPrefs.GetString(predecessor));
                    Assert.AreEqual(stage == 3, EditorPrefs.HasKey(successor));
                    Assert.AreEqual(untouched, EditorPrefs.GetString(other));
                    if (stage == 3)
                    {
                        Assert.AreEqual(savedNew, EditorPrefs.GetString(successor));
                        EditorPrefs.SetString(index, valid);
                        EditorPrefs.SetString(predecessor, before);
                        EditorPrefs.DeleteKey(successor);
                    }
                }

                // A concurrent edit to the predecessor must survive rollback.
                string foreign = before.Replace("\"pinned\":false", "\"pinned\":true");
                Assert.AreNotEqual(before, foreign);
                Register(8, 0, observe: key =>
                {
                    if (key != predecessor) return;
                    EditorPrefs.SetString(key, foreign);
                    throw new IOException("Concurrent mesh edit.");
                });
                Assert.AreEqual(foreign, EditorPrefs.GetString(predecessor));
                Assert.AreEqual(valid, EditorPrefs.GetString(index));
                Assert.AreEqual(untouched, EditorPrefs.GetString(other));
                string conflict = EditorPrefs.GetString(intentKey);
                Assert.IsNotEmpty(conflict);
                var blocked = Assert.Throws<System.Reflection.TargetInvocationException>(() => Reopen());
                Assert.IsInstanceOf<IOException>(blocked.InnerException);
                Assert.AreEqual(conflict, EditorPrefs.GetString(intentKey));
                Assert.AreEqual(foreign, EditorPrefs.GetString(predecessor));
                Assert.AreEqual(valid, EditorPrefs.GetString(index));
            }
            finally
            {
                EditorPrefs.DeleteKey(intentKey);
                EditorPrefs.DeleteKey(index);
                foreach (string key in keys) EditorPrefs.DeleteKey(key);
                foreach (string path in assets) AssetDatabase.DeleteAsset(path);
            }
        }
    }
}
