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
                Send("{'t':'sync','objects':1}");
                Send("{'t':'material','key':1,'material126':'aa','maps':{'Base Map':{'texture':3,'non_color':false}},'gltf':{}}");
                MakeObject(a, 42, "Room");
                Send("{'t':'sync_end'}");
                var mesh = TwoSubmeshes();
                Send("{'t':'mesh','id':42,'bin':" + mesh.Length + "}", mesh);
                var go = a.Objects[42];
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
                Send(Frame("preview", "3", "map_2_aa_Base_Map", "material_aa", head), png);
                Send(Frame("final", "3", "map_2_aa_Base_Map", "material_aa", head), png);
                var renderer = go.GetComponent<MeshRenderer>();
                var linked = renderer.sharedMaterials[0];
                Assert.IsNotNull(linked.mainTexture);
                var before = linked.mainTexture;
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
                foreach (string item in new[] { "nativeMeshes", "42.created", "42.root", "42.mesh", "42.max", "42.map_2_aa_Base_Map", "inventory" })
                    EditorPrefs.DeleteKey(journal + item);
            }
        }
    }
}
