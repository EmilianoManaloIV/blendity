// SPDX-License-Identifier: GPL-2.0-or-later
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
        static void InvokeLighting(string method, params object[] args)
        {
            var callback = typeof(LiveLinkApplier).GetMethod(method,
                System.Reflection.BindingFlags.NonPublic | System.Reflection.BindingFlags.Static);
            Assert.IsNotNull(callback);
            callback.Invoke(null, args);
        }

        [TestCase("matching")]
        [TestCase("reset matching")]
        [TestCase("reset temporary")]
        [TestCase("opened assigned")]
        [TestCase("reload assigned")]
        [TestCase("temporary copy")]
        [TestCase("untitled")]
        [TestCase("inactive")]
        [TestCase("closed")]
        [TestCase("native")]
        [TestCase("sentinel")]
        [TestCase("assigned")]
        [TestCase("local scale")]
        [TestCase("moved")]
        [TestCase("charts")]
        public void AfterBuildRestoresOnlyMissingVerifiedEditorLighting(string state)
        {
            var link = BakedReceiver(new LiveLinkApplier());
            var renderer = link.GetComponent<MeshRenderer>();
            scenePath = AssetDatabase.GenerateUniqueAssetPath("Assets/BlendityAfterBuild.unity");
            Assert.IsTrue(EditorSceneManager.SaveScene(testScene, scenePath));
            InvokeLighting("FlushLighting");
            LightmapSettings.lightmaps = System.Array.Empty<LightmapData>();
            renderer.lightmapIndex = -1;
            string path = state == "temporary copy" || state == "reset temporary" ? "Temp/BuildCopy.unity" :
                state == "untitled" ? "" : testScene.path;
            InvokeLighting("QueueAfterBuild", path);
            InvokeLighting("QueueAfterBuild", path);
            Assert.IsEmpty(LightmapSettings.lightmaps);

            // These changes arrive between processing the copy and the editor tick.
            if (state.StartsWith("reset ", System.StringComparison.Ordinal))
                InvokeLighting("ResetLightingOwnership");
            const System.Reflection.BindingFlags flags =
                System.Reflection.BindingFlags.NonPublic | System.Reflection.BindingFlags.Static;
            if (state == "opened assigned")
            {
                var pending = typeof(LiveLinkApplier).GetField("pendingLighting", flags);
                ((System.Collections.Generic.HashSet<Scene>)pending.GetValue(null)).Add(testScene);
            }
            if (state == "reload assigned")
                typeof(LiveLinkApplier).GetField("restoreLoaded", flags).SetValue(null, true);
            if (state == "inactive") Assert.IsTrue(SceneManager.SetActiveScene(originalScene));
            if (state == "closed")
            {
                Assert.IsTrue(EditorSceneManager.CloseScene(testScene, true));
                int count = LightmapSettings.lightmaps.Length;
                InvokeLighting("FlushLighting");
                Assert.AreEqual(count, LightmapSettings.lightmaps.Length);
                return;
            }
            if (state == "native")
                LightmapSettings.lightmaps = new[] { new LightmapData { lightmapColor = Texture2D.whiteTexture } };
            if (state == "sentinel") renderer.lightmapIndex = 65534;
            if (state.EndsWith("assigned", System.StringComparison.Ordinal)) renderer.lightmapIndex = 3;
            if (state == "local scale") renderer.lightmapScaleOffset = Vector4.one;
            if (state == "moved") link.transform.position += Vector3.up;
            if (state == "charts") link.BakedMesh.uv2 = new Vector2[link.BakedMesh.vertexCount];
            int index = renderer.lightmapIndex;
            var scale = renderer.lightmapScaleOffset;
            InvokeLighting("FlushLighting");
            if (state == "matching" || state == "reset matching")
            {
                Assert.AreEqual(0, renderer.lightmapIndex);
                Assert.AreEqual(1, LightmapSettings.lightmaps.Length);
                Assert.AreEqual(link.BakedPage.GetInstanceID(), LightmapSettings.lightmaps[0].lightmapColor.GetInstanceID());
                renderer.lightmapIndex = -1;
                LightmapSettings.lightmaps = System.Array.Empty<LightmapData>();
                InvokeLighting("FlushLighting");
                Assert.IsEmpty(LightmapSettings.lightmaps);
                return;
            }
            Assert.AreEqual(index, renderer.lightmapIndex);
            Assert.AreEqual(scale, renderer.lightmapScaleOffset);
            if (state == "native")
                Assert.AreEqual(Texture2D.whiteTexture, LightmapSettings.lightmaps[0].lightmapColor);
            else if (state != "inactive") Assert.IsEmpty(LightmapSettings.lightmaps);
        }

        [TestCase(false, false, 0)]
        [TestCase(true, false, 0)]
        [TestCase(false, true, 0)]
        [TestCase(true, true, 0)]
        [TestCase(false, false, 3)]
        [TestCase(true, false, 3)]
        [TestCase(false, false, 65534)]
        [TestCase(true, false, 65534)]
        public void EmptyAtlasRespectsForeignSlots(bool afterBuild, bool terrain, int slot)
        {
            var receiver = BakedReceiver(new LiveLinkApplier()).GetComponent<MeshRenderer>();
            scenePath = AssetDatabase.GenerateUniqueAssetPath("Assets/BlendityMixedLighting.unity");
            Assert.IsTrue(EditorSceneManager.SaveScene(testScene, scenePath));
            InvokeLighting("FlushLighting");
            LightmapSettings.lightmaps = System.Array.Empty<LightmapData>();
            receiver.lightmapIndex = -1;
            if (afterBuild) InvokeLighting("QueueAfterBuild", scenePath);

            var data = terrain ? new TerrainData() : null;
            var foreign = terrain ? Terrain.CreateTerrainGameObject(data) : new GameObject("Native renderer");
            try
            {
                if (terrain) foreign.GetComponent<Terrain>().lightmapIndex = slot;
                else foreign.AddComponent<MeshRenderer>().lightmapIndex = slot;
                if (afterBuild) InvokeLighting("FlushLighting");
                else InvokeLighting("InstallBuildLighting", testScene);

                Assert.AreEqual(slot, terrain ? foreign.GetComponent<Terrain>().lightmapIndex :
                    foreign.GetComponent<MeshRenderer>().lightmapIndex);
                if (slot == 65534)
                {
                    Assert.AreEqual(1, LightmapSettings.lightmaps.Length);
                    Assert.AreEqual(0, receiver.lightmapIndex);
                }
                else
                {
                    Assert.IsEmpty(LightmapSettings.lightmaps);
                    Assert.That(receiver.lightmapIndex, Is.EqualTo(-1).Or.EqualTo(65535));
                }
            }
            finally
            {
                Object.DestroyImmediate(foreign);
                if (data) Object.DestroyImmediate(data);
            }
        }

        [UnityTest]
        public System.Collections.IEnumerator AfterBuildRebindsSharedAndDistinctPagesOnTheEditorTick()
        {
            var gallery = GallerySession();
            GalleryPages(gallery, 1);
            scenePath = AssetDatabase.GenerateUniqueAssetPath("Assets/BlendityGalleryAfterBuild.unity");
            Assert.IsTrue(EditorSceneManager.SaveScene(testScene, scenePath));
            InvokeLighting("FlushLighting");

            // Simulate the SDK clearing transient bindings while leaving the saved pages intact.
            LightmapSettings.lightmaps = System.Array.Empty<LightmapData>();
            for (int id = 41; id <= 44; ++id)
                gallery.Objects[id].GetComponent<MeshRenderer>().lightmapIndex = -1;
            InvokeLighting("QueueAfterBuild", scenePath);
            InvokeLighting("QueueAfterBuild", scenePath);
            Assert.IsEmpty(LightmapSettings.lightmaps);
            yield return WaitForLightingPass();

            Assert.AreEqual(3, LightmapSettings.lightmaps.Length);
            for (int id = 41; id <= 44; ++id)
            {
                var go = gallery.Objects[id];
                AssertAtlasPage(go.GetComponent<BlendityLink>().BakedPage, go.GetComponent<MeshRenderer>(),
                    10 + System.Math.Min(id - 41, 2));
            }
            Assert.AreEqual(gallery.Objects[43].GetComponent<MeshRenderer>().lightmapIndex,
                gallery.Objects[44].GetComponent<MeshRenderer>().lightmapIndex);
        }

        [TestCase("valid")]
        [TestCase("direct")]
        [TestCase("outside build")]
        [TestCase("local scale")]
        [TestCase("moved")]
        [TestCase("charts")]
        [TestCase("native")]
        [TestCase("missing light")]
        public void BuildOnlyRestoresVerifiedAtlas(string state)
        {
            var link = BakedReceiver(new LiveLinkApplier());
            var renderer = link.GetComponent<MeshRenderer>();
            var expected = link.BakedPage;
            renderer.lightmapIndex = -1;
            LightmapSettings.lightmaps = System.Array.Empty<LightmapData>();
            Light sun = null;
            if (state == "direct")
            {
                var obj = new GameObject("Linked Sun");
                sun = obj.AddComponent<Light>();
                sun.type = LightType.Directional;
                var source = obj.AddComponent<BlendityLink>();
                source.Kind = "light";
                link.BakedDirectLights = new[] { source };
            }
            if (state == "local scale") renderer.lightmapScaleOffset = Vector4.one;
            if (state == "moved") link.transform.position += Vector3.up;
            if (state == "charts") link.BakedMesh.uv2 = new Vector2[link.BakedMesh.vertexCount];
            if (state == "missing light") link.BakedDirectLights = new BlendityLink[] { null };
            if (state == "native")
            {
                LightmapSettings.lightmaps = new[] { new LightmapData { lightmapColor = Texture2D.whiteTexture } };
                renderer.lightmapIndex = 0;
                expected = Texture2D.whiteTexture;
            }

            if (state == "outside build")
            {
                var type = typeof(LiveLinkApplier).Assembly.GetType("Blendity.LiveLink.LiveLinkBuildLighting");
                type.GetMethod("OnProcessScene").Invoke(System.Activator.CreateInstance(type), new object[] { testScene, null });
            }
            else InvokeLighting("InstallBuildLighting", testScene);
            if (sun)
            {
                Assert.IsTrue(sun.bakingOutput.isBaked);
                Assert.AreEqual(MixedLightingMode.Subtractive, sun.bakingOutput.mixedLightingMode);
            }
            if (state == "valid" || state == "native" || state == "direct")
            {
                Assert.AreEqual(1, LightmapSettings.lightmaps.Length);
                Assert.AreEqual(0, renderer.lightmapIndex);
                // Unity can recreate a managed wrapper when a texture is reimported.
                // Require the same live native texture, even for equal names and bytes.
                var actual = LightmapSettings.lightmaps[0].lightmapColor;
                Assert.IsTrue(expected && actual);
                Assert.AreEqual(expected.GetInstanceID(), actual.GetInstanceID());
            }
            else
            {
                Assert.IsEmpty(LightmapSettings.lightmaps);
                Assert.That(renderer.lightmapIndex, Is.EqualTo(-1).Or.EqualTo(65535));
            }
        }
    }
}
