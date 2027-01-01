// SPDX-License-Identifier: GPL-2.0-or-later
using System.Linq;
using System.Reflection;
using UnityEditor;
using UnityEditor.SceneManagement;
using NUnit.Framework;
using UnityEngine;

namespace Blendity.LiveLink.Tests
{
    public partial class ReplayTests
    {
        static void ReflectionFrame(LiveLinkApplier a, int revision, int depth)
        {
            string fields = depth == 0 ? "'retire':true" :
                "'position':[0,0,0],'up':[0,1,0],'forward':[0,0,1],'center':[0,0,0]," +
                "'size_m':[10,10," + depth + "],'mode':0,'resolution':128,'near_m':0.3," +
                "'far_m':1000,'projection':true,'hdr':true,'mask':-1,'blend_m':1,'intensity':1,'importance':1";
            Apply(a, ("{'t':'ll125_lights','v':1,'feature':'lights','peer':'" + a.Peer +
                "','scene':'" + a.Scene + "','session':'" + a.Session + "','owner':'42','revision':'" + revision +
                "','body':{'type':'probe','kind':1,'owner':'42','revision':'" + revision + "'," +
                fields + "}}").Replace('\'','"'));
        }

        static string PairedReflectionKey() =>
            (string)typeof(LiveLinkApplier).GetMethod("SceneKey", BindingFlags.Static | BindingFlags.NonPublic)
                .Invoke(null, null);

        static LiveLinkApplier PairedReflectionSession(string pair)
        {
            var a = new LiveLinkApplier();
            var bytes = (byte[])typeof(LiveLinkApplier).GetMethod("Hello", BindingFlags.Instance | BindingFlags.NonPublic)
                .Invoke(a, null);
            Assert.LessOrEqual(bytes.Length, 512);
            string hello = System.Text.Encoding.UTF8.GetString(bytes);
            foreach (var feature in new[] { "rp=1", "history127=1", "references127=1", "save1549=1",
                                           "managed127=1", "geometry126=1", "texture126=1", "recovery126=1",
                                           "transport=1", "\"png126\":true", "\"vg\":1", "\"ac\":" })
                StringAssert.Contains(feature, hello);
            if (a.Pipeline == "builtin" || a.Pipeline == "urp")
                foreach (var feature in new[] { "ack=1", "bake127=1", "atlas=1" })
                    StringAssert.Contains(feature, hello);
            string[] ids = pair.Split('/');
            string peer = "'peer':'" + a.Peer + "','scene':'" + ids[2] + "','session':'reflection'";
            void Send(string text) => Apply(a, text.Replace((char)39, '"'));
            Send("{'t':'ll125','v':1,'ready':true," + peer + "}");
            Send("{'t':'sync126','project':'" + ids[0] + "','branch':'" + ids[1] +
                "','mode':'protect'," + peer + "}");
            Send("{'t':'sync','objects':1}");
            Send("{'t':'object','id':42,'kind':'empty','active':true}");
            Send("{'t':'sync_end'}");
            return a;
        }

        static void InlineReflection(LiveLinkApplier a, int revision, string capture, int depth = 10)
        {
            string fields = "'position':[0,0,0],'up':[0,1,0],'forward':[0,0,1],'center':[1,2,3]," +
                "'size_m':[10,10," + depth + "],'mode':0,'resolution':16,'near_m':0.3," +
                "'far_m':1000,'projection':true,'hdr':true,'mask':-1,'blend_m':1,'intensity':1,'importance':1";
            Apply(a, ("{'t':'ll125_lights','v':1,'feature':'lights','peer':'" + a.Peer +
                "','scene':'" + a.Scene + "','session':'" + a.Session + "','owner':'42','revision':'" + revision +
                "','body':{'type':'probe','kind':1,'owner':'42','revision':'" + revision + "'," +
                fields + ",'capture':" + capture + "}}").Replace((char)39, '"'));
        }

        static string ReflectionPixels(int revision, int bias = 0)
        {
            var data = new System.Text.StringBuilder();
            for (int f = 0; f < 6; ++f)
                for (int y = 0; y < 16; ++y)
                    for (int x = 0; x < 16; ++x)
                    {
                        if (data.Length != 0) data.Append(',');
                        data.Append(f + 1 + bias).Append(',').Append(y).Append(',').Append(x);
                    }
            return "{'source':'blendity','revision':'" + revision +
                "','format':'cube_rgb','count':1536,'size':16,'data':[" + data + "]}";
        }

        [Test]
        public void InlineReflectionRequiresProjectPairing()
        {
            var a = ProbeSession();
            InlineReflection(a, 1, ReflectionPixels(1));
            Assert.IsFalse(a.Objects[42].GetComponent<ReflectionProbe>());
        }

        [Test]
        public void PairedReflectionKeepsSixHdrFacesAcrossReplayAndProtectsArtistChanges()
        {
            scenePath = AssetDatabase.GenerateUniqueAssetPath("Assets/BlendityInlineReflection.unity");
            Assert.IsTrue(EditorSceneManager.SaveScene(testScene, scenePath));
            string key = PairedReflectionKey();
            string pair = new string('p', 32) + "/" + new string('b', 32) + "/" + new string('s', 32);
            string journal = key + "." + Hash128.Compute(pair) + ".";
            string first = null, second = null, third = null;
            try
            {
                EditorPrefs.SetString(key, pair);
                var a = PairedReflectionSession(pair);
                var owner = a.Objects[42];
                // The compact offer does not grant the remaining lights family.
                void OtherLighting(string body)
                {
                    Apply(a, ("{'t':'ll125_lights','feature':'lights','v':1,'peer':'" + a.Peer +
                        "','scene':'" + a.Scene + "','session':'" + a.Session + "','owner':'42'," +
                        "'revision':'1','body':{" + body + "}}").Replace((char)39, '"'));
                }
                var notice = a.LightingNotice;
                OtherLighting("'type':'probe_group','positions':[[0,0,0]],'enabled':true");
                Assert.IsFalse(owner.GetComponent<LightProbeGroup>());
                OtherLighting("'type':'probe','kind':0,'owner':'42','revision':'1','position':[0,0,0]," +
                    "'center':[0,0,0],'size_m':[10,10,10],'up':[0,1,0],'forward':[0,0,1],'capture':null");
                Assert.IsFalse(a.TryGetProbeBounds(42, out _));
                OtherLighting("'type':'lights','lights':[]");
                var revisions = typeof(LiveLinkApplier).GetField("lightRevisions",
                    BindingFlags.Instance | BindingFlags.NonPublic).GetValue(a) as System.Collections.IDictionary;
                Assert.IsFalse(revisions.Contains(42L));
                Assert.AreEqual(notice, a.LightingNotice);
                var maps = LightmapSettings.lightmaps;
                var mode = LightmapSettings.lightmapsMode;
                InlineReflection(a, 1, ReflectionPixels(1));
                var probe = owner.GetComponent<ReflectionProbe>();
                Assert.IsTrue(probe, a.LightingNotice);
                Assert.AreEqual(UnityEngine.Rendering.ReflectionProbeMode.Custom, probe.mode);
                Assert.AreEqual(new Vector3(1, 2, 3), probe.center);
                var cube = probe.customBakedTexture as Cubemap;
                Assert.IsTrue(cube, a.LightingNotice);
                first = AssetDatabase.GetAssetPath(cube);
                StringAssert.StartsWith("Assets/Blendity Live Link/Reflections/", first);
                Assert.AreEqual(TextureFormat.RGBAFloat, cube.format);
                Assert.Greater(cube.mipmapCount, 1);
                for (int f = 0; f < 6; ++f)
                {
                    var face = cube.GetPixels((CubemapFace)f);
                    Assert.AreEqual(256, face.Length);
                    Assert.AreEqual(new Color(f + 1, 0, 0, 1), face[0]);
                    Assert.AreEqual(new Color(f + 1, 15, 0, 1), face[240]);
                    Assert.AreEqual(new Color(f + 1, 0, 15, 1), face[15]);
                }
                string guid = AssetDatabase.AssetPathToGUID(first);
                Assert.IsTrue(EditorSceneManager.SaveScene(testScene));
                InlineReflection(a, 2, ReflectionPixels(2));
                Assert.AreSame(cube, probe.customBakedTexture);
                Assert.IsFalse(testScene.isDirty, "An identical capture should not dirty the scene.");
                InlineReflection(a, 1, ReflectionPixels(1, 10), 25);
                Assert.AreEqual(10, probe.size.z);
                foreach (string malformed in new[] {
                    ReflectionPixels(3).Replace("'size':16", "'size':32"),
                    ReflectionPixels(3).Replace("'count':1536", "'count':1535"),
                    ReflectionPixels(3).Replace("'source':'blendity'", "'source':'unity'"),
                    ReflectionPixels(3).Replace("[1,0,0,", "[-1,0,0,"),
                    ReflectionPixels(3).Replace("[1,0,0,", "[1,0,"),
                    ReflectionPixels(3).Replace("[1,0,0,", "[1e100,0,0,"),
                    ReflectionPixels(2), "false" })
                {
                    InlineReflection(a, 3, malformed, 25);
                    Assert.AreSame(cube, probe.customBakedTexture);
                    Assert.AreEqual(10, probe.size.z);
                }
                owner.transform.position = Vector3.up;
                InlineReflection(a, 3, ReflectionPixels(3, 10), 25);
                Assert.AreSame(cube, probe.customBakedTexture);
                Assert.AreEqual(10, probe.size.z);
                owner.transform.position = Vector3.zero;
                InlineReflection(a, 3, "null", 26);
                Assert.AreSame(cube, probe.customBakedTexture);
                Assert.AreEqual(26, probe.size.z);
                Assert.IsTrue(EditorSceneManager.SaveScene(testScene));
                Assert.IsTrue(EditorSceneManager.CloseScene(testScene, true));
                testScene = EditorSceneManager.OpenScene(scenePath, OpenSceneMode.Additive);
                UnityEngine.SceneManagement.SceneManager.SetActiveScene(testScene);
                a = PairedReflectionSession(pair);
                owner = a.Objects[42];
                probe = owner.GetComponent<ReflectionProbe>();
                cube = probe.customBakedTexture as Cubemap;
                Assert.IsTrue(cube);
                Assert.AreEqual(guid, AssetDatabase.AssetPathToGUID(AssetDatabase.GetAssetPath(cube)));
                Assert.AreEqual(new Color(6, 15, 0, 1), cube.GetPixels(CubemapFace.NegativeZ)[240]);
                InlineReflection(a, 1, ReflectionPixels(1), 26);
                Assert.AreSame(cube, probe.customBakedTexture, a.LightingNotice);
                string[] ids = pair.Split('/');
                Apply(a, ("{'t':'inventory126','peer':'" + a.Peer + "','session':'" + a.Session +
                    "','project':'" + ids[0] + "','branch':'" + ids[1] + "','scene':'" + ids[2] +
                    "','mode':'protect','revision':'1','objects':[]}").Replace((char)39, '"'));
                Assert.AreSame(owner, a.Objects[42]);
                var link = owner.GetComponent<BlendityLink>();
                string stamp = link.LinkedReflectionStamp;
                InlineReflection(a, 2, "null", 12);
                Assert.AreEqual(26, probe.size.z);
                ReflectionFrame(a, 3, 0);
                Assert.AreSame(probe, owner.GetComponent<ReflectionProbe>());
                Assert.AreSame(cube, probe.customBakedTexture);
                Assert.AreEqual(stamp, link.LinkedReflectionStamp);
                Assert.AreSame(probe, link.LinkedReflectionProbe);
                // Neither refused revision can block the next authorized update.
                Apply(a, "{\"t\":\"object\",\"id\":42,\"kind\":\"empty\",\"active\":true}");
                var other = new GameObject("Shared local probe").AddComponent<ReflectionProbe>();
                other.mode = UnityEngine.Rendering.ReflectionProbeMode.Custom;
                other.customBakedTexture = cube;
                InlineReflection(a, 2, ReflectionPixels(2, 10), 26);
                var replacement = probe.customBakedTexture as Cubemap;
                Assert.IsTrue(replacement, a.LightingNotice);
                Assert.AreNotSame(cube, replacement);
                second = AssetDatabase.GetAssetPath(replacement);
                Assert.AreSame(cube, other.customBakedTexture);
                Assert.AreEqual(new Color(1, 0, 0, 1), cube.GetPixels(CubemapFace.PositiveX)[0]);
                Assert.AreEqual(new Color(11, 0, 0, 1), replacement.GetPixels(CubemapFace.PositiveX)[0]);
                ReflectionFrame(a, 3, 0);
                Assert.IsFalse(probe, "Retirement removes the unchanged linked component.");
                Assert.IsTrue(replacement, "Retirement must not delete a potentially shared asset.");
                InlineReflection(a, 4, ReflectionPixels(4), 26);
                probe = owner.GetComponent<ReflectionProbe>();
                Assert.IsTrue(probe, a.LightingNotice);
                var edited = probe.customBakedTexture as Cubemap;
                Assert.IsTrue(edited);
                third = AssetDatabase.GetAssetPath(edited);
                edited.SetPixel(CubemapFace.PositiveX, 0, 0, Color.magenta);
                edited.Apply();
                InlineReflection(a, 5, ReflectionPixels(5), 12);
                Assert.AreSame(edited, probe.customBakedTexture);
                Assert.AreEqual(26, probe.size.z);
                ReflectionFrame(a, 6, 0);
                Assert.IsTrue(probe, "Retirement must preserve the edited probe.");
                Assert.AreEqual(mode, LightmapSettings.lightmapsMode);
                CollectionAssert.AreEqual(maps.Select(m => m.lightmapColor),
                    LightmapSettings.lightmaps.Select(m => m.lightmapColor));
            }
            finally
            {
                EditorPrefs.DeleteKey(key);
                EditorPrefs.DeleteKey(journal + "42.created");
                EditorPrefs.DeleteKey(journal + "inventory");
                if (!string.IsNullOrEmpty(first)) AssetDatabase.DeleteAsset(first);
                if (!string.IsNullOrEmpty(second)) AssetDatabase.DeleteAsset(second);
                if (!string.IsNullOrEmpty(third)) AssetDatabase.DeleteAsset(third);
            }
        }

        [TestCase(false)]
        [TestCase(true)]
        public void ReopenedReflectionProbeFollowsGalleryExpansionUnlessEdited(bool edited)
        {
            var a = ProbeSession();
            ReflectionFrame(a, 1, 10);
            var probe = a.Objects[42].GetComponent<ReflectionProbe>();
            Assert.IsTrue(probe, a.LightingNotice);
            if (edited) probe.intensity = 2;
            SaveAndReopen();

            a = ProbeSession();
            var owner = a.Objects[42];
            var reopened = owner.GetComponent<ReflectionProbe>();
            Assert.IsTrue(reopened);
            Assert.AreEqual(reopened, owner.GetComponent<BlendityLink>().LinkedReflectionProbe);
            ReflectionFrame(a, 2, 26);
            Assert.AreEqual(reopened, owner.GetComponents<ReflectionProbe>().Single());
            Assert.AreEqual(edited ? 10 : 26, reopened.size.z, a.LightingNotice);
            Assert.AreEqual(edited ? 2 : 1, reopened.intensity);
            ReflectionFrame(a, 3, 0);
            Assert.AreEqual(edited, owner.GetComponent<ReflectionProbe>() != null);
            var link = owner.GetComponent<BlendityLink>();
            Assert.IsFalse(link.LinkedReflectionProbe);
            Assert.IsTrue(string.IsNullOrEmpty(link.LinkedReflectionStamp));
            ReflectionFrame(a, 4, 26);
            Assert.AreEqual(edited ? 10 : 26, owner.GetComponent<ReflectionProbe>().size.z);
        }

        [TestCase(false)]
        [TestCase(true)]
        public void ReflectionSyncPreservesNativeAndReplacementProbes(bool replaced)
        {
            var a = ProbeSession();
            var owner = a.Objects[42];
            if (replaced)
            {
                ReflectionFrame(a, 1, 10);
                Object.DestroyImmediate(owner.GetComponent<ReflectionProbe>());
                ReflectionFrame(a, 2, 26);
                Assert.IsFalse(owner.GetComponent<ReflectionProbe>());
            }
            var local = owner.AddComponent<ReflectionProbe>();
            local.size = Vector3.one * 10;
            local.boxProjection = true;
            ReflectionFrame(a, 3, 26);
            Assert.AreEqual(10, local.size.z);
            ReflectionFrame(a, 4, 0);
            Assert.AreEqual(local, owner.GetComponents<ReflectionProbe>().Single());
        }

        [TestCase(false)]
        [TestCase(true)]
        public void LinkingAnOlderProbeLetsItFollowTheNextSyncUnlessEdited(bool edited)
        {
            var a = ProbeSession();
            var owner = a.Objects[42];
            var probe = owner.AddComponent<ReflectionProbe>();
            probe.size = Vector3.one * 10;
            ReflectionFrame(a, 1, 26);
            Assert.AreEqual(10, probe.size.z);
            StringAssert.Contains("Select", a.LightingNotice);

            Assert.IsTrue(a.TryLinkReflection(probe));
            Assert.AreEqual(10, probe.size.z);
            if (edited) probe.intensity = 2;
            SaveAndReopen();

            a = ProbeSession();
            owner = a.Objects[42];
            var reopened = owner.GetComponent<ReflectionProbe>();
            Assert.IsFalse(a.TryLinkReflection(reopened));
            ReflectionFrame(a, 1, 26);
            Assert.AreEqual(reopened, owner.GetComponents<ReflectionProbe>().Single());
            Assert.AreEqual(edited ? 10 : 26, reopened.size.z, a.LightingNotice);
            Assert.AreEqual(edited ? 2 : 1, reopened.intensity);
        }

        [Test]
        public void LinkingAProbeRejectsObjectsOutsideTheCurrentLinkedHierarchy()
        {
            var a = ProbeSession();
            var owner = a.Objects[42];
            var probe = owner.AddComponent<ReflectionProbe>();
            owner.transform.SetParent(null);
            Assert.IsFalse(a.TryLinkReflection(probe));
            Assert.IsFalse(owner.GetComponent<BlendityLink>().LinkedReflectionProbe);
            Assert.IsFalse(a.TryLinkReflection(null));
        }

        [Test]
        public void RetiredEditedProbeStaysGoneAfterAnOlderUpdateIsReplayed()
        {
            var a = ProbeSession();
            var owner = a.Objects[42];
            ReflectionFrame(a, 1, 10);
            var local = owner.GetComponent<ReflectionProbe>();
            local.intensity = 2;
            ReflectionFrame(a, 2, 26);
            ReflectionFrame(a, 3, 0);
            Assert.AreEqual(local, owner.GetComponent<ReflectionProbe>());
            Assert.AreEqual(2, local.intensity);
            Object.DestroyImmediate(local);
            ReflectionFrame(a, 2, 26);
            Assert.IsFalse(owner.GetComponent<ReflectionProbe>());
            ReflectionFrame(a, 4, 26);
            Assert.AreEqual(26, owner.GetComponent<ReflectionProbe>().size.z);
        }

        [Test]
        public void CaptureRefusesLocalEditedAndDetachedProbes()
        {
            var a = ProbeSession();
            var owner = a.Objects[42];
            var probe = owner.AddComponent<ReflectionProbe>();
            Assert.IsFalse(a.TryCaptureReflection(probe));
            Assert.IsTrue(a.TryLinkReflection(probe));
            probe.intensity = 2;
            Assert.IsFalse(a.TryCaptureReflection(probe));
            probe.intensity = 1;
            owner.transform.SetParent(null);
            Assert.IsFalse(a.TryCaptureReflection(probe));
            Assert.IsFalse(probe.bakedTexture);
        }

        [Test]
        public void CapturedReflectionSurvivesReopeningAndReplayWithTheSameLightmaps()
        {
            if (SystemInfo.graphicsDeviceType == UnityEngine.Rendering.GraphicsDeviceType.Null)
                Assert.Ignore("Reflection capture needs a graphics device.");
            var a = ProbeSession();
            ReflectionFrame(a, 1, 10);
            var probe = a.Objects[42].GetComponent<ReflectionProbe>();
            var page = new Texture2D(8, 8);
            string path = null;
            try
            {
                LightmapSettings.lightmaps = new[] { new LightmapData { lightmapColor = page } };
                Assert.IsTrue(a.TryCaptureReflection(probe), a.LightingNotice);
                Assert.AreEqual(UnityEngine.Rendering.ReflectionProbeMode.Custom, probe.mode);
                path = UnityEditor.AssetDatabase.GetAssetPath(probe.customBakedTexture);
                StringAssert.StartsWith("Assets/Blendity Live Link/Reflections/", path);
                Assert.IsInstanceOf<Cubemap>(probe.customBakedTexture);
                Assert.AreEqual(128, probe.customBakedTexture.width);
                Assert.AreEqual(page, LightmapSettings.lightmaps.Single().lightmapColor);
                SaveAndReopen();

                a = ProbeSession();
                var reopened = a.Objects[42].GetComponent<ReflectionProbe>();
                Assert.AreEqual(UnityEngine.Rendering.ReflectionProbeMode.Custom, reopened.mode);
                Assert.AreEqual(path, UnityEditor.AssetDatabase.GetAssetPath(reopened.customBakedTexture));
                var maps = LightmapSettings.lightmaps;
                ReflectionFrame(a, 1, 26);
                Assert.AreEqual(26, reopened.size.z, a.LightingNotice);
                Assert.AreEqual(UnityEngine.Rendering.ReflectionProbeMode.Custom, reopened.mode);
                Assert.AreEqual(path, UnityEditor.AssetDatabase.GetAssetPath(reopened.customBakedTexture));
                CollectionAssert.AreEqual(maps.Select(m => m.lightmapColor),
                    LightmapSettings.lightmaps.Select(m => m.lightmapColor));
            }
            finally
            {
                if (!string.IsNullOrEmpty(path)) UnityEditor.AssetDatabase.DeleteAsset(path);
                Object.DestroyImmediate(page);
            }
        }

        [Test]
        public void ReflectionSyncKeepsAnArtistAssignedCubemap()
        {
            var a = ProbeSession();
            ReflectionFrame(a, 1, 10);
            var probe = a.Objects[42].GetComponent<ReflectionProbe>();
            var texture = new Cubemap(16, TextureFormat.RGBA32, false);
            try
            {
                probe.customBakedTexture = texture;
                Assert.AreEqual(texture, probe.customBakedTexture);
                ReflectionFrame(a, 2, 26);
                ReflectionFrame(a, 3, 0);
                Assert.IsTrue(probe);
                Assert.AreEqual(10, probe.size.z);
                Assert.AreEqual(texture, probe.customBakedTexture);
            }
            finally { Object.DestroyImmediate(texture); }
        }
    }
}
