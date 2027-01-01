// SPDX-License-Identifier: GPL-2.0-or-later
using System.Collections;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text;
using NUnit.Framework;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.TestTools;

namespace Blendity.LiveLink.Tests
{
    public partial class ReplayTests
    {
        static void GalleryPages(LiveLinkApplier a, int revision)
        {
            using var stream = new MemoryStream();
            using var writer = new BinaryWriter(stream);
            var keys = new ulong[3];
            for (int i = 0; i < keys.Length; ++i)
            {
                writer.Write(Encoding.ASCII.GetBytes("BAP1"));
                writer.Write(1);
                writer.Write(1);
                writer.Write(4);
                writer.Write(new byte[32]);
                writer.Write((float)(revision * 10 + i));
                writer.Write(0f);
                writer.Write(0f);
                ulong hash = 14695981039346656037UL;
                foreach (byte b in stream.ToArray().Skip(i * 60))
                    hash = unchecked((hash ^ b) * 1099511628211UL);
                keys[i] = hash;
            }
            var owners = new[] { 41, 42, 43, 44 };
            var placement = typeof(LiveLinkApplier).GetMethod("Placement", BindingFlags.Static | BindingFlags.NonPublic);
            foreach (int id in owners)
            {
                writer.Write(Encoding.ASCII.GetBytes("BAB1"));
                writer.Write(keys[System.Math.Min(id - 41, 2)]);
                writer.Write(2UL);
                writer.Write((ulong)placement.Invoke(null, new object[] { a.Objects[id].transform.localToWorldMatrix }));
                writer.Write((ulong)revision);
                foreach (float n in new float[] { 8, 1, 1, 0, 0 }) writer.Write(n);
            }
            foreach (int id in owners)
            {
                var mesh = a.Objects[id].GetComponent<MeshFilter>().sharedMesh;
                foreach (int index in mesh.triangles)
                {
                    var point = mesh.vertices[index];
                    writer.Write(index);
                    writer.Write(index);
                    writer.Write(point.x);
                    writer.Write(point.y);
                    writer.Write(point.z);
                    writer.Write(.1f - point.x * .2f);
                    writer.Write(.1f + point.y * .2f);
                }
            }
            string pages = string.Join(",", keys.Select(k => "{'id':'" + k + "','size':60}"));
            string bindings = string.Join(",", owners.Select(id => "{'owner':'" + id + "','size':56}"));
            string corners = string.Join(",", owners.Select(id => "{'owner':'" + id + "','size':168}"));
            string body = "{'pages':[" + pages + "],'bindings':[" + bindings + "],'corners':[" + corners +
                "],'clears':[],'directLights':['45']}";
            Bulk(a, "atlas", revision, body, stream.ToArray());
            Assert.IsEmpty(Diagnostic(a));
        }

        [Test]
        public void GalleryRefreshKeepsZeroScaleLightmapSentinel()
        {
            var a = new LiveLinkApplier();
            var link = BakedReceiver(a);
            var renderer = link.GetComponent<MeshRenderer>();
            renderer.lightmapIndex = 65534;
            int original = renderer.lightmapIndex;
            Assert.That(original, Is.EqualTo(65534).Or.EqualTo(-2));
            var pages = LightmapSettings.lightmaps.Select(x => x.lightmapColor).ToArray();
            ApplyMesh(new LiveLinkApplier(), 1558);
            Assert.AreEqual(original, renderer.lightmapIndex);
            CollectionAssert.AreEqual(pages, LightmapSettings.lightmaps.Select(x => x.lightmapColor).ToArray());
        }

        static LiveLinkApplier GallerySession()
        {
            var a = Session();
            for (int id = 41; id <= 44; ++id)
            {
                Apply(a, "{\"t\":\"object\",\"id\":" + id + ",\"kind\":\"mesh\",\"static\":true}");
                ApplyMesh(a, id);
            }
            Apply(a, "{\"t\":\"object\",\"id\":45,\"kind\":\"light\"}");
            return a;
        }

        [Test]
        public void PairedRefreshRestoresMissingPageWithoutWritingPrefabSharedMesh()
        {
            scenePath = AssetDatabase.GenerateUniqueAssetPath("Assets/BlendityMissingPage.unity");
            Assert.IsTrue(EditorSceneManager.SaveScene(testScene, scenePath));
            var type = typeof(LiveLinkApplier);
            var flags = BindingFlags.Instance | BindingFlags.NonPublic;
            string key = (string)type.GetMethod("SceneKey", BindingFlags.Static | BindingFlags.NonPublic).Invoke(null, null);
            const string pair = "p/b/room";
            string journal = key + "." + Hash128.Compute(pair) + ".";
            string external = AssetDatabase.GenerateUniqueAssetPath("Assets/BlendityChartReference.prefab");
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
                var go = a.Objects[42];
                var renderer = go.GetComponent<MeshRenderer>();
                var page = go.GetComponent<BlendityLink>().BakedPage;
                Assert.IsTrue(page);
                Assert.AreSame(page, LightmapSettings.lightmaps[renderer.lightmapIndex].lightmapColor);
                Assert.AreEqual(first.vertexCount, first.uv2.Length);
                Assert.AreEqual(first.vertexCount, first.tangents.Length);
                Assert.IsTrue(EditorSceneManager.SaveScene(testScene));

                // A loaded MeshFilter would trip the live owner guard before testing the saved dependency. A prefab can also use a mesh as a particle shape.
                var copy = new GameObject("Artist reference", typeof(ParticleSystem));
                try
                {
                    var shape = copy.GetComponent<ParticleSystem>().shape;
                    shape.shapeType = ParticleSystemShapeType.Mesh;
                    shape.mesh = first;
                    Assert.IsTrue(PrefabUtility.SaveAsPrefabAsset(copy, external));
                }
                finally { Object.DestroyImmediate(copy); }
                string path = AssetDatabase.GetAssetPath(first);
                CollectionAssert.Contains(AssetDatabase.GetDependencies(external, false), path);
                var stored = File.ReadAllBytes(path);
                var chart = first.uv2;
                Assert.IsFalse(EditorUtility.IsDirty(first));
                int dirty = EditorUtility.GetDirtyCount(first);

                // Simulate the missing runtime slots before deferred lighting restoration.
                LightmapSettings.lightmaps = System.Array.Empty<LightmapData>();
                renderer.lightmapIndex = -1;
                Assert.IsFalse(Lightmapping.lightingDataAsset);
                Send("{'t':'mesh','id':42,'topology':42,'verts':4,'bin':" + bytes.Length +
                    ",'meshSource':'mesh_42','instanceMode':'follow'}", bytes);
                a.FlushMeshAssets();
                Assert.IsEmpty(Diagnostic(a));
                Assert.AreSame(page, go.GetComponent<BlendityLink>().BakedPage);
                Assert.AreSame(page, LightmapSettings.lightmaps[renderer.lightmapIndex].lightmapColor);
                Assert.AreSame(first, go.GetComponent<MeshFilter>().sharedMesh);
                Assert.IsFalse(EditorUtility.IsDirty(first));
                Assert.AreEqual(dirty, EditorUtility.GetDirtyCount(first));
                CollectionAssert.AreEqual(chart, first.uv2);
                CollectionAssert.AreEqual(stored, File.ReadAllBytes(path));
            }
            finally
            {
                type.GetMethod("CloseReceiver", flags).Invoke(a, null);
                if (AssetDatabase.LoadMainAssetAtPath(external)) AssetDatabase.DeleteAsset(external);
                foreach (string guid in EditorPrefs.GetString(journal + "nativeMeshes", "").Split(','))
                {
                    string path = AssetDatabase.GUIDToAssetPath(guid);
                    if (path.StartsWith(MeshFolder, System.StringComparison.Ordinal)) AssetDatabase.DeleteAsset(path);
                    EditorPrefs.DeleteKey(journal + "mesh." + guid);
                }
                foreach (string suffix in new[] { "nativeMeshes", "42.created", "43.created" })
                    EditorPrefs.DeleteKey(journal + suffix);
                EditorPrefs.DeleteKey(key);
            }
        }

        [Test]
        public void AtlasAppliesAllGalleryLightmapsWithoutPerRendererLogs()
        {
            var a = GallerySession();
            int messages = 0;
            void CountAssignments(string message, string stack, LogType type)
            {
                if (type == LogType.Log && message.StartsWith("Live Link applied ", System.StringComparison.Ordinal))
                    ++messages;
            }

            Application.logMessageReceived += CountAssignments;
            try { GalleryPages(a, 1); }
            finally { Application.logMessageReceived -= CountAssignments; }

            Assert.AreEqual(0, messages);
            for (int id = 41; id <= 44; ++id)
            {
                var go = a.Objects[id];
                AssertAtlasPage(go.GetComponent<BlendityLink>().BakedPage, go.GetComponent<MeshRenderer>(),
                    10 + System.Math.Min(id - 41, 2));
            }
        }

        [UnityTest]
        public IEnumerator ReopenedGalleryReplacesThreePagesForFourReceivers()
        {
            yield return RefreshGallery(false);
        }

        [UnityTest]
        public IEnumerator ReopenedGalleryKeepsSharedAndForeignSlotsAtTheirOriginalIndices()
        {
            yield return RefreshGallery(true);
        }

        [UnityTest]
        public IEnumerator GallerySurvivesScriptReloadWithNativeArrayIntact()
        {
            yield return RefreshGallery(true, true);
        }

        [UnityTest]
        public IEnumerator ScriptReloadKeepsGalleryAtThreePages()
        {
            yield return RefreshGallery(false, true);
        }

        [UnityTest]
        public IEnumerator ScriptReloadRejectsReplacedOrDirectionalSlots()
        {
            var a = GallerySession();
            GalleryPages(a, 1);
            var type = typeof(LiveLinkApplier);
            var flags = BindingFlags.Static | BindingFlags.NonPublic;
            type.GetMethod("RememberSlots", flags).Invoke(null, null);
            ((IDictionary)type.GetField("appended", flags).GetValue(null)).Clear();
            var maps = LightmapSettings.lightmaps;
            maps[0].lightmapColor = Texture2D.whiteTexture;
            maps[1].lightmapDir = Texture2D.whiteTexture;
            maps[2].shadowMask = Texture2D.whiteTexture;
            LightmapSettings.lightmaps = maps;
            type.GetMethod("RecoverSlots", flags).Invoke(null, null);
            Assert.IsEmpty((IDictionary)type.GetField("appended", flags).GetValue(null));
            yield break;
        }

        IEnumerator RefreshGallery(bool pinned, bool reload = false)
        {
            var a = GallerySession();
            GalleryPages(a, 1);
            SaveAndReopen();
            yield return WaitForLightingPass();
            a = Session();
            var maps = LightmapSettings.lightmaps;
            Assert.AreEqual(3, maps.Length);
            var old = a.Objects[43].GetComponent<BlendityLink>().BakedPage;
            var chart = a.Objects[43].GetComponent<MeshFilter>().sharedMesh.uv2;
            Assert.AreEqual(6, chart.Length);
            int shared = a.Objects[43].GetComponent<MeshRenderer>().lightmapIndex;
            MeshRenderer local = null, foreign = null;
            if (pinned)
            {
                local = new GameObject("Shared page", typeof(MeshRenderer)).GetComponent<MeshRenderer>();
                local.lightmapIndex = shared;
                local.gameObject.SetActive(false);
                foreign = new GameObject("Native page", typeof(MeshRenderer)).GetComponent<MeshRenderer>();
                LightmapSettings.lightmaps = maps.Concat(new[] { new LightmapData {
                    lightmapColor = Texture2D.whiteTexture
                } }).ToArray();
                foreign.lightmapIndex = 3;
            }
            if (reload)
            {
                var type = typeof(LiveLinkApplier);
                var flags = BindingFlags.Static | BindingFlags.NonPublic;
                type.GetMethod("RememberSlots", flags).Invoke(null, null);
                ((IDictionary)type.GetField("appended", flags).GetValue(null)).Clear();
                // A second reload before the delayed restore must retain the first handoff.
                type.GetMethod("RememberSlots", flags).Invoke(null, null);
                type.GetMethod("RecoverSlots", flags).Invoke(null, null);
                a = Session();
            }
            for (int id = 41; id <= 44; ++id) ApplyMesh(a, id);
            GalleryPages(a, 2);
            maps = LightmapSettings.lightmaps;
            Assert.AreEqual(pinned ? 5 : 3, maps.Length);
            for (int id = 41; id <= 44; ++id)
            {
                var go = a.Objects[id];
                var link = go.GetComponent<BlendityLink>();
                AssertAtlasPage(link.BakedPage, go.GetComponent<MeshRenderer>(), 20 + System.Math.Min(id - 41, 2));
                CollectionAssert.AreEqual(chart, link.BakedMesh.uv2);
            }
            Assert.AreEqual(a.Objects[43].GetComponent<MeshRenderer>().lightmapIndex,
                a.Objects[44].GetComponent<MeshRenderer>().lightmapIndex);
            var light = a.Objects[45].GetComponent<Light>().bakingOutput;
            Assert.IsTrue(light.isBaked);
            Assert.AreEqual(MixedLightingMode.Subtractive, light.mixedLightingMode);
            if (!pinned) yield break;
            Assert.AreEqual(shared, local.lightmapIndex);
            Assert.IsTrue(maps[shared].lightmapColor == old);
            Assert.AreEqual(3, foreign.lightmapIndex);
            Assert.IsTrue(maps[3].lightmapColor == Texture2D.whiteTexture);
        }
    }
}
