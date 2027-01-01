// SPDX-License-Identifier: GPL-2.0-or-later
using System;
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
        [Test]
        public void UnityOffersSavedReferencesAndBakesWithThreeFullProjectIds()
        {
            scenePath = AssetDatabase.GenerateUniqueAssetPath("Assets/FullPair.unity");
            Assert.IsTrue(EditorSceneManager.SaveScene(testScene, scenePath));
            var type = typeof(LiveLinkApplier);
            var key = (string)type.GetMethod("SceneKey", BindingFlags.Static | BindingFlags.NonPublic).Invoke(null, null);
            Assert.IsNotEmpty(key);
            string pair = Guid.NewGuid().ToString("N") + "/" + Guid.NewGuid().ToString("N") + "/" +
                          Guid.NewGuid().ToString("N");
            Assert.AreEqual(98, pair.Length);
            try
            {
                EditorPrefs.SetString(key, pair);
                for (int reconnect = 0; reconnect < 2; ++reconnect)
                {
                    var a = new LiveLinkApplier();
                    var bytes = (byte[])type.GetMethod("Hello", BindingFlags.Instance | BindingFlags.NonPublic).Invoke(a, null);
                    Assert.LessOrEqual(bytes.Length, 512);
                    string hello = Encoding.UTF8.GetString(bytes);
                    StringAssert.Contains("\"pair126\":\"" + pair + "\"", hello);
                    StringAssert.Contains("\"app\":\"Unity", hello);
                    StringAssert.Contains("save1549=1", hello);
                    StringAssert.Contains("references127=1", hello);
                    StringAssert.Contains("managed127=1", hello);
                    StringAssert.Contains("transport=1", hello);
                    if (a.Pipeline == "builtin" || a.Pipeline == "urp")
                    {
                        StringAssert.Contains("bake127=1", hello);
                        StringAssert.Contains("atlas=1", hello);
                        StringAssert.Contains("ack=1", hello);
                    }
                    Assert.IsNotNull(MiniJson.Parse(hello));
                }
            }
            finally { EditorPrefs.DeleteKey(key); }
        }

        [TestCase("protect")]
        [TestCase("two_way")]
        [TestCase("automatic")]
        public void PairedDestinationRemovalRequiresLocalDecisionUnlessAutomatic(string mode)
        {
            scenePath = AssetDatabase.GenerateUniqueAssetPath("Assets/BlendityMissingReplay.unity");
            Assert.IsTrue(EditorSceneManager.SaveScene(testScene, scenePath));
            const BindingFlags method = BindingFlags.Instance | BindingFlags.NonPublic;
            var type = typeof(LiveLinkApplier);
            string key = (string)type.GetMethod("SceneKey", BindingFlags.Static | BindingFlags.NonPublic).Invoke(null, null);
            Assert.IsNotEmpty(key);
            string hash = Hash128.Compute("p/b/s").ToString();
            string pending = key + ".missing." + hash;
            string journal = key + "." + hash + ".";
            var a = new LiveLinkApplier();
            try
            {
                EditorPrefs.SetString(key, "p/b/s");
                type.GetMethod("Hello", method).Invoke(a, null);
                string peer = "'peer':'" + a.Peer + "','session':'sc','scene':'s'";
                void Send(string text) => Apply(a, text.Replace((char)39, '"'));
                Send("{'t':'ll125','v':1,'ready':true," + peer + "}");
                Send("{'t':'sync126','project':'p','branch':'b','mode':'" + mode + "'," + peer + "}");
                Send("{'t':'sync','objects':1}");
                MakeObject(a, 71, "Missing");
                Send("{'t':'sync_end'}");
                UnityEngine.Object.DestroyImmediate(a.Objects[71]);
                if (mode != "automatic")
                {
                    Assert.Throws<FormatException>(() => MakeObject(a, 71, "Replacement"));
                    Assert.AreEqual("71", EditorPrefs.GetString(pending));
                    Assert.IsFalse(a.Objects[71]);
                    EditorPrefs.SetBool(pending + ".71", true);
                }
                MakeObject(a, 71, "Replacement");
                Assert.IsTrue(a.Objects[71]);
                Assert.IsFalse(EditorPrefs.HasKey(pending + ".71"));
                UnityEngine.Object.DestroyImmediate(a.Objects[71]);
                EditorPrefs.SetBool(journal + "71.unlink", true);
                Send("{'t':'sync','objects':2}");
                MakeObject(a, 71, "Unlinked");
                MakeObject(a, 72, "Neighbor");
                Send("{'t':'sync_end'}");
                Send("{'t':'inventory126','catalog126':1,'retention_days':7,'objects':['71','72']," +
                    "'project':'p','branch':'b','mode':'" + mode + "','revision':'4'," + peer + "}");
                Assert.IsFalse(a.Objects[71]);
                Assert.IsTrue(a.Objects[72]);
                Assert.IsNull(type.GetField("catalogRevision", method).GetValue(a), "Offline replay cannot authorize recovery");
            }
            finally
            {
                type.GetMethod("CloseReceiver", method).Invoke(a, null);
                foreach (string item in new[] { key, pending, pending + ".71", journal + "71.created",
                    journal + "71.unlink", journal + "72.created", journal + "inventory" })
                    EditorPrefs.DeleteKey(item);
            }
        }

        [Test]
        public void PendingEmissionSurvivesStandardValidationAndProtectsLocalEdits()
        {
            var a = new LiveLinkApplier();
            if (a.Pipeline != "builtin") Assert.Ignore("Requires Unity's built-in Standard shader.");
            scenePath = AssetDatabase.GenerateUniqueAssetPath("Assets/BlendityEmissionReplay.unity");
            Assert.IsTrue(EditorSceneManager.SaveScene(testScene, scenePath));
            var type = typeof(LiveLinkApplier);
            const BindingFlags method = BindingFlags.Instance | BindingFlags.NonPublic;
            string key = (string)type.GetMethod("SceneKey", BindingFlags.Static | BindingFlags.NonPublic).Invoke(null, null);
            const string pair = "p/b/s";
            string journal = key + "." + Hash128.Compute(pair) + ".";
            void Send(string text, byte[] bytes = null) => Apply(a, text.Replace((char)39, '"'), bytes);
            void CheckEmission(Material material, bool enabled)
            {
                Assert.AreEqual(enabled, material.IsKeywordEnabled("_EMISSION"));
                Assert.AreEqual(enabled ? MaterialGlobalIlluminationFlags.BakedEmissive :
                    MaterialGlobalIlluminationFlags.EmissiveIsBlack, material.globalIlluminationFlags);
            }
            void ValidateStandard(Material material)
            {
                var inspector = (MaterialEditor)UnityEditor.Editor.CreateEditor(material);
                try
                {
                    Assert.NotNull(inspector.customShaderGUI);
                    inspector.customShaderGUI.ValidateMaterial(material);
                }
                finally { UnityEngine.Object.DestroyImmediate(inspector); }
            }
            try
            {
                EditorPrefs.SetString(key, pair);
                type.GetMethod("Hello", method).Invoke(a, null);
                string peer = "'peer':'" + a.Peer + "','session':'xx','scene':'s'";
                Send("{'t':'ll125','v':1,'ready':true," + peer + "}");
                Send("{'t':'sync126','project':'p','branch':'b','mode':'protect'," + peer + "}");
                Send("{'t':'sync','objects':1}");
                Send("{'t':'material','key':1,'material126':'aa','name':'Painted dome'," +
                    "'gltf':{'emissiveFactor':[1,1,1]},'maps':{'Base Map':{'texture':3,'non_color':false}}}");
                Send("{'t':'material','key':2,'material126':'bb','gltf':{}}");
                MakeObject(a, 42, "Dome");
                Send("{'t':'sync_end'}");
                var go = a.Objects[42];
                var renderer = go.GetComponent<MeshRenderer>();
                var pending = renderer.sharedMaterials[0];
                Assert.AreEqual("Standard", pending.shader.name);
                Assert.IsNull(pending.mainTexture);
                CheckEmission(pending, true);
                ValidateStandard(pending);
                CheckEmission(pending, true);

                var mesh = TwoSubmeshes();
                string frame = "{'t':'mesh','id':42,'bin':" + mesh.Length + "}";
                Send(frame, mesh);
                var native = go.GetComponent<MeshFilter>().sharedMesh;
                manualMeshPath = AssetDatabase.GetAssetPath(native);
                Assert.AreEqual(6, native.vertexCount);
                var pixels = new Texture2D(2, 2);
                var png = pixels.EncodeToPNG();
                UnityEngine.Object.DestroyImmediate(pixels);
                // Resolve the emission map while the base map is still pending.
                Send("{'t':'texture','key':4,'format':'png','width':2,'height':2,'bin':" + png.Length + "}", png);
                Send("{'t':'material','key':1,'material126':'aa','gltf':{},'maps':{" +
                    "'Base Map':{'texture':3,'non_color':false},'Emission Map':{'texture':4,'non_color':false}}}");
                var mapOnly = renderer.sharedMaterials[0];
                Assert.NotNull(mapOnly.GetTexture("_EmissionMap"));
                CheckEmission(mapOnly, false);
                ValidateStandard(mapOnly);
                CheckEmission(mapOnly, false);
                Send(frame, mesh);
                Assert.AreSame(native, go.GetComponent<MeshFilter>().sharedMesh);
                Assert.NotNull(renderer.sharedMaterials[0].GetTexture("_EmissionMap"));
                CheckEmission(renderer.sharedMaterials[0], false);
                Send("{'t':'material','key':1,'material126':'aa','name':'Painted dome'," +
                    "'gltf':{'emissiveFactor':[1,1,1]},'maps':{'Base Map':{'texture':3,'non_color':false}}}");
                Send("{'t':'texture','key':3,'format':'png','width':2,'height':2,'bin':" + png.Length + "}", png);
                var resolved = renderer.sharedMaterials[0];
                Assert.NotNull(resolved.mainTexture);
                CheckEmission(resolved, true);
                resolved.DisableKeyword("_EMISSION");
                Assert.Throws<FormatException>(() => Send(frame, mesh));
                Assert.IsFalse(resolved.IsKeywordEnabled("_EMISSION"));
                resolved.EnableKeyword("_EMISSION");
                var original = resolved.color;
                resolved.color = Color.magenta;
                Assert.Throws<FormatException>(() => Send(frame, mesh));
                Assert.AreEqual(Color.magenta, resolved.color);
                resolved.color = original;
                Send("{'t':'material','key':1,'material126':'aa','gltf':{}}");
                CheckEmission(renderer.sharedMaterials[0], false);
                Assert.IsNull(renderer.sharedMaterials[0].GetTexture("_EmissionMap"));
            }
            finally
            {
                type.GetMethod("CloseReceiver", method).Invoke(a, null);
                EditorPrefs.DeleteKey(key);
                EditorPrefs.DeleteKey(journal + "mesh." + EditorPrefs.GetString(journal + "nativeMeshes"));
                EditorPrefs.DeleteKey(journal + "nativeMeshes");
                EditorPrefs.DeleteKey(journal + "42.created");
            }
        }

        [TestCase("conversion")]
        [TestCase("local material")]
        [TestCase("local property block")]
        [TestCase("local transform")]
        [TestCase("local mesh")]
        [TestCase("local renderer")]
        [TestCase("unlinked")]
        [TestCase("deleted")]
        [TestCase("legacy")]
        [TestCase("ordinary")]
        public void DecalConversion1679RetiresOnlyTheConfirmedOverlay(string scenario)
        {
            scenePath = AssetDatabase.GenerateUniqueAssetPath("Assets/DecalConversion.unity");
            Assert.IsTrue(EditorSceneManager.SaveScene(testScene, scenePath));
            var type = typeof(LiveLinkApplier);
            const BindingFlags method = BindingFlags.Instance | BindingFlags.NonPublic;
            string key = (string)type.GetMethod("SceneKey", BindingFlags.Static | BindingFlags.NonPublic).Invoke(null, null);
            const string pair = "p/b/s";
            string journal = key + "." + Hash128.Compute(pair) + ".";
            LiveLinkApplier a = null;
            Mesh replacement = null;
            string session = null;
            void Send(string json, byte[] bytes = null) => Apply(a, json.Replace((char)39, '"'), bytes);
            void Connect()
            {
                a = new LiveLinkApplier();
                type.GetMethod("Hello", method).Invoke(a, null);
                string peer = "'peer':'" + a.Peer + "','session':'conversion','scene':'s'";
                session = "'project':'p','branch':'b','mode':'protect'," + peer;
                Send("{'t':'ll125','v':1,'ready':true," + peer + "}");
                Send("{'t':'sync126'," + session + "}");
            }
            void Inventory(int revision, string owners, string extra = "")
            {
                Send("{'t':'inventory126'," + session + ",'revision':'" + revision +
                    "','catalog126':1,'retention_days':7,'objects':[" + owners + "]" + extra + "}");
            }
            string wrapped = scenario == "legacy" ? "" : ",'wrappedDecal':" + (scenario == "ordinary" ? "false" : "true");
            void Wrap()
            {
                Send("{'t':'material','key':1,'material126':'aa','gltf':{}}");
                Send("{'t':'material','key':2,'material126':'bb','gltf':{}}");
                Send("{'t':'object','id':42,'name':'Dome graphic','kind':'mesh','active':true," +
                    "'renderMesh':true,'materials':[1,2]" + wrapped + "}");
            }
            try
            {
                EditorPrefs.SetString(key, pair);
                Connect();
                Send("{'t':'sync','objects':1}");
                Wrap();
                Send("{'t':'sync_end'}");
                var bytes = TwoSubmeshes();
                Send("{'t':'mesh','id':42,'bin':" + bytes.Length + "}", bytes);
                var owner = a.Objects[42];
                var link = owner.GetComponent<BlendityLink>();
                var renderer = owner.GetComponent<MeshRenderer>();
                var filter = owner.GetComponent<MeshFilter>();
                var mesh = filter.sharedMesh;
                manualMeshPath = AssetDatabase.GetAssetPath(mesh);
                string guid = MeshGuid(mesh);
                const string converted = ",'uvOnlyDecals':['42','93']";
                Inventory(1, "'42'");
                Assert.Throws<FormatException>(() => Inventory(2, "'42'", converted));
                Assert.Throws<FormatException>(() => Inventory(2, "", ",'uvOnlyDecals':['42','42']"));
                Assert.Throws<FormatException>(() => Inventory(2, "", ",'uvOnlyDecals':['42',1]"));
                Assert.Throws<FormatException>(() => Inventory(2, "", ",'uvOnlyDecals':false"));
                Inventory(2, "");
                Inventory(2, "", converted);
                Assert.IsTrue(renderer.enabled, "An omission or stale inventory cannot hide an overlay.");
                switch (scenario)
                {
                    case "local material": renderer.sharedMaterials[0].color = Color.magenta; break;
                    case "local property block":
                        var block = new MaterialPropertyBlock();
                        block.SetColor("_Color", Color.magenta);
                        renderer.SetPropertyBlock(block, 0);
                        Assert.IsTrue(renderer.HasPropertyBlock());
                        break;
                    case "local transform": owner.transform.localPosition = Vector3.up; break;
                    case "local mesh":
                        replacement = UnityEngine.Object.Instantiate(mesh);
                        filter.sharedMesh = replacement;
                        break;
                    case "local renderer":
                        var slots = renderer.sharedMaterials;
                        UnityEngine.Object.DestroyImmediate(renderer);
                        renderer = owner.AddComponent<MeshRenderer>();
                        renderer.sharedMaterials = slots;
                        break;
                    case "unlinked": EditorPrefs.SetBool(journal + "42.unlink", true); break;
                    case "deleted": EditorPrefs.SetString(journal + "42.root", "3/delete/root"); break;
                }
                Inventory(4, "", converted);
                Assert.IsFalse(a.Objects.ContainsKey(93), "A new UV-only decal never creates a GameObject.");
                Assert.IsTrue(owner.activeSelf);
                Assert.AreSame(owner, a.Objects[42]);
                Assert.AreEqual(guid, link.MeshAssetGuid(0));
                Assert.AreEqual(scenario != "conversion", renderer.enabled);
                Assert.AreEqual(scenario == "conversion", link.RendererHiddenByLink);
                if (scenario == "local property block")
                {
                    var savedBlock = new MaterialPropertyBlock();
                    renderer.GetPropertyBlock(savedBlock, 0);
                    Assert.AreEqual(Color.magenta, savedBlock.GetColor("_Color"));
                }
                if (scenario != "conversion") return;
                Assert.AreSame(mesh, filter.sharedMesh);
                Assert.IsTrue(EditorSceneManager.SaveScene(testScene, scenePath));
                type.GetMethod("CloseReceiver", method).Invoke(a, null);
                a = null;
                Assert.IsTrue(EditorSceneManager.CloseScene(testScene, true));
                testScene = EditorSceneManager.OpenScene(scenePath, OpenSceneMode.Additive);
                Assert.IsTrue(UnityEngine.SceneManagement.SceneManager.SetActiveScene(testScene));
                Connect();
                Send("{'t':'sync','objects':0}");
                Send("{'t':'sync_end'}");
                Inventory(5, "", converted);
                owner = a.Objects[42];
                renderer = owner.GetComponent<MeshRenderer>();
                Assert.IsFalse(renderer.enabled);
                Assert.IsTrue(owner.GetComponent<BlendityLink>().RendererHiddenByLink);
                Wrap();
                Inventory(6, "'42'");
                Assert.IsTrue(renderer.enabled);
                Assert.IsFalse(owner.GetComponent<BlendityLink>().RendererHiddenByLink);
                Assert.AreEqual(guid, MeshGuid(owner.GetComponent<MeshFilter>().sharedMesh));
                Assert.AreSame(owner, a.Objects[42]);
            }
            finally
            {
                if (a != null) type.GetMethod("CloseReceiver", method).Invoke(a, null);
                if (replacement) UnityEngine.Object.DestroyImmediate(replacement);
                EditorPrefs.DeleteKey(key);
                EditorPrefs.DeleteKey(journal + "mesh." + EditorPrefs.GetString(journal + "nativeMeshes"));
                foreach (string item in new[] { "nativeMeshes", "42.created", "42.unlink", "42.root", "inventory" })
                    EditorPrefs.DeleteKey(journal + item);
            }
        }

        [Test]
        public void PairedPreviewKeepsNativeMeshUntilExactAndProtectsOmittedOwners()
        {
            scenePath = AssetDatabase.GenerateUniqueAssetPath("Assets/BlendityPairedReplay.unity");
            Assert.IsTrue(EditorSceneManager.SaveScene(testScene, scenePath));
            var type = typeof(LiveLinkApplier);
            var key = (string)type.GetMethod("SceneKey", BindingFlags.Static | BindingFlags.NonPublic).Invoke(null, null);
            Assert.IsNotEmpty(key);
            const string pair = "p/b/s";
            string journal = key + "." + Hash128.Compute(pair) + ".";
            var a = new LiveLinkApplier();
            const BindingFlags method = BindingFlags.Instance | BindingFlags.NonPublic;
            try
            {
                Assert.Throws<FormatException>(() => Apply(a, "{\"t\":\"sync126\"}"));
                Assert.Throws<FormatException>(() => Apply(a, "{\"t\":\"inventory126\"}"));
                EditorPrefs.SetString(key, pair);
                var hello = (byte[])type.GetMethod("Hello", method).Invoke(a, null);
                StringAssert.Contains("\"pair126\":\"p/b/s\"", Encoding.UTF8.GetString(hello));
                StringAssert.Contains("references127=1", Encoding.UTF8.GetString(hello));
                StringAssert.Contains("save1549=1", Encoding.UTF8.GetString(hello));
                Assert.LessOrEqual(hello.Length, 512);
                Apply(a, "{\"t\":\"sync\"}");
                MakeObject(a, 99, "Unpaired");
                Assert.IsFalse(a.Objects.ContainsKey(99));
                string peer = "'peer':'" + a.Peer + "','session':'xx'";
                string source = "'project':'p','branch':'b','scene':'s'";
                string session = peer + "," + source + ",'mode':'protect'";
                void Send(string text, byte[] bytes = null) => Apply(a, text.Replace('\'', '"'), bytes);
                Send("{'t':'ll125','v':1,'ready':true,'scene':'s'," + peer + "}");
                Send("{'t':'sync126'," + session + "}");
                // Exercise real stream framing, including the empty binary array.
                // Offline sockets refuse the reply, so inspect the accepted ticket.
                var transfer = type.GetField("referenceTransfer", method).GetValue(a);
                var ticket = transfer.GetType().GetField("latest", method);
                string poll = "{'t':'referencePoll127','request':'42','offset':0," + peer + "," + source + "}";
                Send(poll.Replace("'branch':'b'", "'branch':'other'"));
                Send(poll.Replace("'session':'xx'", "'session':'yy'"));
                Assert.AreEqual(0UL, ticket.GetValue(transfer));
                Send(poll);
                Assert.AreEqual(42UL, ticket.GetValue(transfer));
                Send("{'t':'sync','objects':1}");
                Send("{'t':'material','key':1,'material126':'aa','maps':{'Base Map':{'texture':3,'non_color':false}},'gltf':{}}");
                // The connected room sends transparent Glass before the ceiling mesh.
                var glassImage = new Texture2D(2, 2);
                var glassBytes = glassImage.EncodeToPNG();
                UnityEngine.Object.DestroyImmediate(glassImage);
                Send("{'t':'material','key':2,'material126':'cc','name':'Glass','maps':{'Base Map':{'texture':4,'non_color':false}}," +
                     "'gltf':{'alphaMode':'BLEND'}}");
                MakeObject(a, 42, "Room");
                Send("{'t':'sync_end'}");
                var mesh = TwoSubmeshes();
                Send("{'t':'mesh','id':42,'bin':" + mesh.Length + "}", mesh);
                var go = a.Objects[42];
                var glass = go.GetComponent<MeshRenderer>().sharedMaterials[1];
                if (glass.shader.name == "Standard")
                {
                    Assert.AreEqual(2f, glass.GetFloat("_Mode"));
                    Assert.AreEqual("Transparent", glass.GetTag("RenderType", false));
                    Assert.IsTrue(glass.IsKeywordEnabled("_ALPHABLEND_ON"));
                    Assert.AreEqual((float)UnityEngine.Rendering.BlendMode.SrcAlpha, glass.GetFloat("_SrcBlend"));
                }
                Send("{'t':'texture','key':4,'format':'png','width':2,'height':2,'bin':" + glassBytes.Length + "}", glassBytes);
                glass = go.GetComponent<MeshRenderer>().sharedMaterials[1];
                Assert.IsNotNull(glass.mainTexture);
                Assert.AreEqual(3000, glass.renderQueue);
                string meshFrame = "{'t':'mesh','id':42,'bin':" + mesh.Length + "}";
                glass.renderQueue = 3001;
                Assert.Throws<FormatException>(() => Send(meshFrame, mesh));
                Assert.AreEqual(3001, glass.renderQueue);
                glass.renderQueue = 3000;
                var offset = glass.mainTextureOffset;
                glass.mainTextureOffset = Vector2.one;
                Assert.Throws<FormatException>(() => Send(meshFrame, mesh));
                Assert.AreEqual(Vector2.one, glass.mainTextureOffset);
                glass.mainTextureOffset = offset;
                Send(meshFrame, mesh);
                Send("{'t':'sync','objects':1}");
                Send("{'t':'material','key':1,'material126':'aa','maps':{'Base Map':{'texture':3,'non_color':false}},'gltf':{}}");
                Send("{'t':'material','key':2,'material126':'cc','name':'Glass','maps':{'Base Map':{'texture':4,'non_color':false}}," +
                     "'gltf':{'alphaMode':'BLEND'}}");
                MakeObject(a, 42, "Room");
                Send("{'t':'sync_end'}");
                Send(meshFrame, mesh);
                Send("{'t':'texture','key':4,'format':'png','width':2,'height':2,'bin':" + glassBytes.Length + "}", glassBytes);
                Assert.AreSame(glass, go.GetComponent<MeshRenderer>().sharedMaterials[1]);
                // Reconnect retained Glass and its original pixels. The new transport
                // alias may refer to a different Texture2D with the same contents.
                var sampler = glass.mainTexture.filterMode;
                var edited = sampler == FilterMode.Point ? FilterMode.Bilinear : FilterMode.Point;
                glass.mainTexture.filterMode = edited;
                string glassHead = "'t':'texture','key':4,'format':'png','width':2,'height':2,'non_color':false,'bin':" + glassBytes.Length;
                Send(Frame("final", "1", "map_2_cc_Base_Map", "material_cc", glassHead + ",'import_mode':'automatic'"), glassBytes);
                var updated = go.GetComponent<MeshRenderer>().sharedMaterials[1];
                Assert.AreEqual(edited, updated.mainTexture.filterMode, "Keep the displayed Glass sampler after reconnect");
                Send(Frame("final", "2", "map_2_cc_Base_Map", "material_cc", glassHead + ",'import_mode':'enforce'"), glassBytes);
                Assert.AreEqual(sampler, go.GetComponent<MeshRenderer>().sharedMaterials[1].mainTexture.filterMode);
                var filter = go.GetComponent<MeshFilter>();
                var native = filter.sharedMesh;
                manualMeshPath = AssetDatabase.GetAssetPath(native);
                string nativeGuid = AssetDatabase.AssetPathToGUID(manualMeshPath);
                StringAssert.StartsWith("Assets/Blendity Live Link/Meshes/", manualMeshPath);
                Assert.AreEqual(nativeGuid, EditorPrefs.GetString(journal + "nativeMeshes"));
                string catalog = journal + "nativeMeshes";
                string conflict = Guid.NewGuid().ToString("N");
                try
                {
                    EditorPrefs.SetString(catalog, nativeGuid + "," + conflict);
                    string inventory = "{'t':'inventory126'," + session +
                        ",'revision':'1','catalog126':1,'retention_days':7,'objects':['42']}";
                    Assert.Throws<System.IO.IOException>(() => Send(inventory), "Missing second catalog row");
                    EditorPrefs.SetString(journal + "mesh." + conflict,
                        EditorPrefs.GetString(journal + "mesh." + nativeGuid).Replace(nativeGuid, conflict));
                    Assert.Throws<System.IO.IOException>(() => Send(inventory.Replace("'1'", "'2'")), "Duplicate slot");
                    Assert.IsNull(type.GetField("catalogRevision", method).GetValue(a));
                }
                finally
                {
                    EditorPrefs.DeleteKey(journal + "mesh." + conflict);
                    EditorPrefs.SetString(catalog, nativeGuid);
                }
                var child = new GameObject("Artist child", typeof(MeshFilter));
                child.transform.SetParent(go.transform, false);
                child.GetComponent<MeshFilter>().sharedMesh = native;
                try
                {
                    Assert.Throws<InvalidOperationException>(() =>
                        Send("{'t':'mesh','id':42,'bin':" + mesh.Length + "}", mesh));
                    Assert.AreSame(native, child.GetComponent<MeshFilter>().sharedMesh);
                }
                finally { UnityEngine.Object.DestroyImmediate(child); }
                Send("{'t':'lod','id':42,'screen':[1,0.2]}");
                string lodHeader = "{'t':'lodmesh','id':42,'level':1,'bin':" + mesh.Length + "}";
                Send(lodHeader, mesh);
                string levelGuid = go.GetComponent<BlendityLink>().MeshAssetGuid(1);
                var levelFilter = Array.Find(go.GetComponentsInChildren<MeshFilter>(true), f =>
                    AssetDatabase.GetAssetPath(f.sharedMesh) == AssetDatabase.GUIDToAssetPath(levelGuid));
                try
                {
                    Assert.IsNotEmpty(levelGuid);
                    levelFilter.sharedMesh = native;
                    Assert.Throws<InvalidOperationException>(() => Send(lodHeader, mesh));
                    Assert.AreSame(native, levelFilter.sharedMesh);
                }
                finally
                {
                    if (levelFilter) levelFilter.sharedMesh = null;
                    string levelPath = AssetDatabase.GUIDToAssetPath(levelGuid);
                    if (!string.IsNullOrEmpty(levelPath) && levelGuid != nativeGuid &&
                        EditorPrefs.HasKey(journal + "mesh." + levelGuid)) AssetDatabase.DeleteAsset(levelPath);
                    EditorPrefs.DeleteKey(journal + "mesh." + levelGuid);
                    EditorPrefs.SetString(catalog, nativeGuid);
                }
                string Frame(string op, string revision, string component, string asset, string header) =>
                    "{" + header + "," + peer + ",'revision126':{'type':'revision126'," + source +
                    ",'object':'42','component':'" + component + "','asset':'" + asset +
                    "','op':'" + op + "','revision':'" + revision + "'}}";
                string rowKey = journal + "mesh." + nativeGuid;
                string beforeChart = EditorPrefs.GetString(rowKey);
                var exact = TwoSubmeshes(true);
                string head = "'t':'mesh','id':42,'bin':" + exact.Length;
                Send(Frame("preview", "2", "mesh", "", head), exact);
                Assert.AreEqual(0, filter.sharedMesh.uv2.Length);
                Send(Frame("final", "2", "mesh", "", head), exact);
                Assert.AreSame(native, filter.sharedMesh);
                Assert.AreEqual(nativeGuid, AssetDatabase.AssetPathToGUID(AssetDatabase.GetAssetPath(native)));
                Assert.AreEqual(new Vector2(.25f, .5f), native.uv2[0]);
                Send(Frame("preview", "2", "mesh", "", head), exact);
                Assert.IsNull(type.GetField("previewMaterials", method).GetValue(a));
                // An ordinary replay with a valid native chart can still write UV0.
                // Require the paired ownership checks even when retaining the mesh.
                var mapped = go.GetComponent<MeshRenderer>();
                var savedMaps = LightmapSettings.lightmaps;
                int savedIndex = mapped.lightmapIndex;
                string afterChart = EditorPrefs.GetString(rowKey);
                var chart = native.uv2;
                var uv0 = native.uv;
                var shared = new GameObject("Artist chart user", typeof(MeshFilter));
                try
                {
                    LightmapSettings.lightmaps = new[] { new LightmapData { lightmapColor = Texture2D.whiteTexture } };
                    mapped.lightmapIndex = 0;
                    shared.GetComponent<MeshFilter>().sharedMesh = native;
                    void Ordinary() => Send("{'t':'mesh','id':42,'bin':" + mesh.Length + "}", mesh);
                    Assert.Throws<InvalidOperationException>(() => Ordinary(), "Shared native chart");
                    shared.GetComponent<MeshFilter>().sharedMesh = null;
                    Assert.AreNotEqual(beforeChart, afterChart);
                    EditorPrefs.SetString(rowKey, beforeChart);
                    Assert.Throws<InvalidOperationException>(() => Ordinary(), "Stale mesh fingerprint");
                    CollectionAssert.AreEqual(uv0, native.uv);
                    CollectionAssert.AreEqual(chart, native.uv2);
                    Assert.AreEqual(beforeChart, EditorPrefs.GetString(rowKey));
                }
                finally
                {
                    EditorPrefs.SetString(rowKey, afterChart);
                    UnityEngine.Object.DestroyImmediate(shared);
                    mapped.lightmapIndex = savedIndex;
                    LightmapSettings.lightmaps = savedMaps;
                }
                var pixel = new Texture2D(2, 2);
                var png = pixel.EncodeToPNG();
                UnityEngine.Object.DestroyImmediate(pixel);
                head = "'t':'texture','key':3,'format':'png','width':2,'height':2,'non_color':false,'bin':" + png.Length;
                Assert.Throws<FormatException>(() => Send(Frame("final", "3", "map_2_bb_Base_Map", "material_bb", head), png));
                Send(Frame("preview", "1", "map_2_aa_Base_Map", "material_aa", head), png);
                Send(Frame("final", "1", "map_2_aa_Base_Map", "material_aa", head), png);
                var renderer = go.GetComponent<MeshRenderer>();
                var linked = renderer.sharedMaterials[0];
                Assert.IsNotNull(linked.mainTexture);
                var originalFilter = linked.mainTexture.filterMode;
                var localFilter = originalFilter == FilterMode.Point ? FilterMode.Bilinear : FilterMode.Point;
                linked.mainTexture.filterMode = localFilter;
                Send(Frame("final", "2", "map_2_aa_Base_Map", "material_aa", head + ",'import_mode':'automatic'"), png);
                linked = renderer.sharedMaterials[0];
                Assert.AreEqual(localFilter, linked.mainTexture.filterMode);
                Send(Frame("final", "3", "map_2_aa_Base_Map", "material_aa", head + ",'import_mode':'enforce'"), png);
                linked = renderer.sharedMaterials[0];
                Assert.AreEqual(originalFilter, linked.mainTexture.filterMode);
                var before = linked.mainTexture;
                string wrongSize = head.Replace("'width':2", "'width':1");
                var mismatch = Assert.Throws<FormatException>(() =>
                    Send(Frame("final", "4", "map_2_aa_Base_Map", "material_aa", wrongSize), png));
                StringAssert.Contains("exported resolution", mismatch.Message);
                Assert.AreSame(before, linked.mainTexture);
                linked.mainTexture = Texture2D.whiteTexture;
                Assert.Throws<FormatException>(() => Send(Frame("final", "4", "map_2_aa_Base_Map", "material_aa", head), png));
                Assert.AreSame(Texture2D.whiteTexture, linked.mainTexture);
                linked.mainTexture = before;
                var originalColor = linked.color;
                linked.color = Color.magenta;
                Assert.Throws<FormatException>(() => Send(Frame("final", "4", "map_2_aa_Base_Map", "material_aa", head), png));
                linked.color = originalColor;
                var original = renderer.sharedMaterials;
                renderer.sharedMaterials = new Material[] { null, original[1] };
                Assert.Throws<FormatException>(() => Send(Frame("final", "4", "map_2_aa_Base_Map", "material_aa", head), png));
                renderer.sharedMaterials = original;
                Send(Frame("final", "4", "map_2_aa_Base_Map", "material_aa", head + ",'import_mode':'export_only'"), png);
                Assert.AreSame(linked, renderer.sharedMaterials[0]);
                Assert.AreSame(before, linked.mainTexture);
                Send("{'t':'inventory126'," + session + ",'revision':'4','objects':[]}");
                Assert.IsTrue(go.activeSelf);
                Send(Frame("final", "4", "mesh", "", "'t':'mesh','id':42,'bin':" + mesh.Length), mesh);
                Assert.AreEqual(new Vector2(.25f, .5f), native.uv2[0]);
                Send("{'t':'material','key':1,'material126':'aa','gltf':{}}");
                Assert.AreSame(linked, renderer.sharedMaterials[0]);
                Assert.AreSame(before, linked.mainTexture);
                Send(Frame("delete", "5", "root", "", "'t':'delete','id':42,'mode':'protect'"));
                Assert.IsTrue(go.activeSelf);
                MakeObject(a, 42, "Resurrected");
                Assert.AreNotEqual("Resurrected", go.name);
                Send(Frame("restore", "6", "root", "", "'t':'restore126','id':42,'mode':'protect'"));
                MakeObject(a, 42, "Restored");
                // A restored history entry arrives as a new full revision. Neither an
                // old in-flight frame nor a frame at the root barrier may win.
                head = "'t':'mesh','id':42,'bin':" + exact.Length;
                var revised = (byte[])exact.Clone();
                // TwoSubmeshes(true) starts its 132-byte BIN with six xyz triples.
                Buffer.BlockCopy(BitConverter.GetBytes(2f), 0, revised, revised.Length - 132 + 28, 4);
                Send(Frame("final", "6", "mesh", "", head), revised);
                Assert.AreEqual(1f, native.vertices[2].y);
                Send(Frame("final", "7", "mesh", "", head), revised);
                Assert.AreEqual(2f, native.vertices[2].y);
                Send(Frame("final", "8", "mesh", "", head), exact);
                Send(Frame("final", "7", "mesh", "", head), revised);
                Assert.AreSame(native, filter.sharedMesh);
                Assert.AreEqual(1f, native.vertices[2].y);
                Assert.AreEqual(nativeGuid, AssetDatabase.AssetPathToGUID(AssetDatabase.GetAssetPath(native)));
                var retained = renderer.sharedMaterials[0];
                Send("{'t':'sync','objects':0}");
                Send("{'t':'material','key':1,'material126':'aa','gltf':{}}");
                Send("{'t':'sync_end'}");
                Assert.AreSame(retained, renderer.sharedMaterials[0]);
            }
            finally
            {
                type.GetMethod("CloseReceiver", method).Invoke(a, null);
                EditorPrefs.DeleteKey(key);
                EditorPrefs.DeleteKey(journal + "mesh." + EditorPrefs.GetString(journal + "nativeMeshes"));
                foreach (string item in new[] { "nativeMeshes", "42.created", "42.root", "42.mesh", "42.max", "42.map_2_aa_Base_Map", "42.map_2_cc_Base_Map", "inventory" })
                    EditorPrefs.DeleteKey(journal + item);
            }
        }
    }
}
