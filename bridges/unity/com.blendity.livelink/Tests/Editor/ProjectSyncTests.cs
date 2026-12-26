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
            }
            finally
            {
                type.GetMethod("CloseReceiver", method).Invoke(a, null);
                foreach (string item in new[] { key, pending, pending + ".71", journal + "71.created" })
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
                string Frame(string op, string revision, string component, string asset, string header) =>
                    "{" + header + "," + peer + ",'revision126':{'type':'revision126'," + source +
                    ",'object':'42','component':'" + component + "','asset':'" + asset +
                    "','op':'" + op + "','revision':'" + revision + "'}}";
                var exact = TwoSubmeshes(true);
                string head = "'t':'mesh','id':42,'bin':" + exact.Length;
                Send(Frame("preview", "2", "mesh", "", head), exact);
                Assert.AreEqual(0, filter.sharedMesh.uv2.Length);
                Send(Frame("final", "2", "mesh", "", head), exact);
                Assert.AreSame(native, filter.sharedMesh);
                Assert.AreEqual(new Vector2(.25f, .5f), native.uv2[0]);
                Send(Frame("preview", "2", "mesh", "", head), exact);
                Assert.IsNull(type.GetField("previewMaterials", method).GetValue(a));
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
                foreach (string item in new[] { "42.created", "42.root", "42.mesh", "42.max", "42.map_2_aa_Base_Map", "inventory" })
                    EditorPrefs.DeleteKey(journal + item);
            }
        }
    }
}
