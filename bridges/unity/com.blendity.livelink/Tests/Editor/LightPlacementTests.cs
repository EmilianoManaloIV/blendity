// SPDX-License-Identifier: GPL-2.0-or-later
using System.Linq;
using NUnit.Framework;
using UnityEngine;

namespace Blendity.LiveLink.Tests
{
    public partial class ReplayTests
    {
        const string FirstLamp = "[0,0,0,0,0,1,1,0,0]";
        const string SecondLamp = "[2,3,4,1,0,0,0,0,-1]";

        static void LightPlacements(LiveLinkApplier a, string rows, string enabled = "true", int intensity = 3)
        {
            string poses = rows == null ? "" : ",'placements':[" + rows + "]";
            Apply(a, ("{'t':'light','id':45,'type':'spot','intensity':" + intensity +
                ",'range':7,'color':[0.4,0.6,0.8],'sourceEnabled':" + enabled + poses + "}").Replace('\'','"'));
        }

        static LiveLinkApplier PlacementSession()
        {
            var a = Session();
            Apply(a, "{\"t\":\"object\",\"id\":45,\"kind\":\"light\"}");
            return a;
        }

        static void MeshLightOwner1676(LiveLinkApplier a, string flag)
        {
            string field = flag == null ? "" : ",'hasLight':" + flag;
            Apply(a, ("{'t':'object','id':45,'kind':'mesh','name':'Lamp housing'" + field + "}").Replace('\'','"'));
        }

        [Test]
        public void MeshLight1676PersistsOnTheHousingAndRetiresOnlyOwnedLights()
        {
            var a = Session();
            MeshLightOwner1676(a, "true");
            var rows = FirstLamp + "," + SecondLamp;
            LightPlacements(a, rows, "false");
            var owner = a.Objects[45];
            Assert.IsFalse(owner.GetComponent<Light>().enabled);
            Assert.IsFalse(owner.GetComponent<BlendityLink>().LinkedPlacementLights[1].enabled);
            LightPlacements(a, rows);
            SaveAndReopen();
            a = Session();
            owner = a.Objects[45];
            var light = owner.GetComponent<Light>();
            var copy = owner.GetComponent<BlendityLink>().LinkedPlacementLights[1];
            Assert.IsTrue(light.enabled && copy.enabled);
            Assert.AreEqual(3, light.intensity);
            Assert.AreEqual(new Vector3(2,3,4), copy.transform.position);
            MeshLightOwner1676(a, null);
            LightPlacements(a, rows, "true", 5);
            Assert.AreEqual(5, light.intensity);
            Assert.AreEqual(5, copy.intensity);
            Assert.AreEqual(2, owner.GetComponentsInChildren<Light>(true).Length);
            var local = new GameObject("User light", typeof(Light));
            local.transform.SetParent(owner.transform, false);
            MeshLightOwner1676(a, "false");
            Assert.IsTrue(light == null && copy == null);
            Assert.IsTrue(local.GetComponent<Light>());
            Assert.IsTrue(owner.GetComponent<MeshRenderer>());
            Assert.AreSame(owner, a.Objects[45]);
            MeshLightOwner1676(a, "true");
            LightPlacements(a, null);
            Assert.IsTrue(owner.GetComponent<Light>().enabled);
        }

        [TestCase(false)]
        [TestCase(true)]
        public void MeshLight1676RespectsEditsToSourceOrCopies(bool editCopy)
        {
            var a = Session();
            MeshLightOwner1676(a, "true");
            LightPlacements(a, FirstLamp + "," + SecondLamp);
            var owner = a.Objects[45];
            var light = owner.GetComponent<Light>();
            var copy = owner.GetComponent<BlendityLink>().LinkedPlacementLights[1];
            var edited = editCopy ? copy : light;
            edited.intensity = 8;
            LightPlacements(a, null);
            MeshLightOwner1676(a, "false");
            Assert.AreEqual(8, edited.intensity);
            Assert.IsTrue(light && copy);
        }

        [Test]
        public void MeshLight1676ValidatesBeforeCreationAndProtectsNativeLights()
        {
            var a = Session();
            MeshLightOwner1676(a, "true");
            var owner = a.Objects[45];
            LightPlacements(a, "[1,2,3]");
            Apply(a, "{\"t\":\"light\",\"id\":45,\"type\":\"point\"}");
            Assert.IsFalse(owner.GetComponent<Light>());
            var native = owner.AddComponent<Light>();
            native.intensity = 11;
            LightPlacements(a, FirstLamp + "," + SecondLamp);
            MeshLightOwner1676(a, "false");
            Assert.AreSame(native, owner.GetComponent<Light>());
            Assert.AreEqual(11, native.intensity);
            Assert.AreEqual(1, owner.GetComponentsInChildren<Light>().Length);
        }

        [Test]
        public void MeshLight1676PreservesEditedShadowBiasAfterReloadAndSourceRemoval()
        {
            var a = Session();
            MeshLightOwner1676(a, "true");
            LightPlacements(a, null);
            var light = a.Objects[45].GetComponent<Light>();
            Assert.IsTrue(light && light.enabled);
            const float bias = 0.37f;
            Assert.AreNotEqual(bias, light.shadowBias);
            light.shadowBias = bias;
            UnityEditor.EditorUtility.SetDirty(light);
            SaveAndReopen();

            a = Session();
            var owner = a.Objects[45];
            light = owner.GetComponent<Light>();
            Assert.AreEqual(bias, light.shadowBias);
            // Simulate an editor restart with only the saved scene available.
            var key = typeof(LiveLinkApplier).GetMethod("StampKey",
                System.Reflection.BindingFlags.NonPublic | System.Reflection.BindingFlags.Static);
            Assert.NotNull(key);
            UnityEditor.SessionState.EraseString((string)key.Invoke(null, new object[] { 45L, light }));
            MeshLightOwner1676(a, "false");
            Assert.IsTrue(light && light.enabled);
            Assert.AreSame(light, owner.GetComponent<Light>());
            Assert.AreEqual(bias, light.shadowBias);
        }

        [Test]
        public void MeshLight1676PreservesAnIdenticalLocalReplacementWhenTheSourceIsRemoved()
        {
            var a = Session();
            MeshLightOwner1676(a, "true");
            LightPlacements(a, null);
            var owner = a.Objects[45];
            var source = owner.GetComponent<Light>();
            Assert.IsTrue(source && source.enabled);
            var temporary = new GameObject("Local light settings");
            try
            {
                var copy = temporary.AddComponent<Light>();
                UnityEditor.EditorUtility.CopySerialized(source, copy);
                Object.DestroyImmediate(source);
                var replacement = owner.AddComponent<Light>();
                UnityEditor.EditorUtility.CopySerialized(copy, replacement);
                Assert.AreEqual(LightType.Spot, replacement.type);
                Assert.AreEqual(3, replacement.intensity);
                Assert.IsTrue(replacement.enabled);
                MeshLightOwner1676(a, "false");
                Assert.IsTrue(replacement && replacement.enabled);
                Assert.AreSame(replacement, owner.GetComponent<Light>());
                Assert.AreEqual(3, replacement.intensity);
            }
            finally
            {
                Object.DestroyImmediate(temporary);
            }
        }

        [Test]
        public void LightPlacementsSupplementalUpdatesPreserveDisplacementAndLocalShadows()
        {
            var a = PlacementSession();
            LightPlacements(a, SecondLamp);
            var owner = a.Objects[45];
            var lamp = owner.GetComponent<BlendityLink>().LinkedPlacementLights[0];
            Apply(a, "{\"t\":\"light\",\"id\":45,\"type\":\"spot\",\"intensity\":6,\"range\":8,\"color\":[1,1,1]}");
            Assert.IsFalse(owner.GetComponent<Light>().enabled);
            Assert.AreEqual(6, lamp.intensity);
            lamp.shadowRadius = 0.75f;
            LightPlacements(a, SecondLamp);
            Assert.AreEqual(0.75f, lamp.shadowRadius);
            LightPlacements(a, null);
            Assert.IsTrue(lamp);
            Apply(a, "{\"t\":\"delete\",\"id\":45}");
            Assert.IsTrue(lamp);
            Assert.AreEqual(0.75f, lamp.shadowRadius);
        }

        [TestCase(FirstLamp, 2)]
        [TestCase(FirstLamp, 129)]
        [TestCase("[1,1,1,0,0,1,1,0,0]", 2)]
        public void EnhancedLightingKeepsOnlyPersistentRenderPlacements(string first, int count)
        {
            var a = PlacementSession();
            LightPlacements(a, first + "," + string.Join(",", Enumerable.Repeat(SecondLamp, count - 1)));
            string row = "{'ordinal':N,'position':[X,0,0],'forward':[0,0,1],'up':[0,1,0]," +
                "'kind':1,'unit':2,'assumed_unit':0,'mode':0,'width_m':1,'height_m':1,'intensity':9," +
                "'range_m':5,'color':[1,1,1],'kelvin':0,'shadows':0,'shadow_strength':1," +
                "'shadow_radius_m':0.5,'shadow_angle_deg':0}";
            string frame = ("{'t':'ll125_lights','v':1,'feature':'lights','peer':'" + a.Peer +
                "','scene':'" + a.Scene + "','session':'" + a.Session + "','owner':'45','revision':'1'," +
                "'body':{'type':'lights','lights':[" + string.Join(",", Enumerable.Range(0, count)
                    .Select(k => row.Replace("N", k.ToString()).Replace("X", k.ToString()))) + "]}}").Replace('\'','"');
            int last = frame.LastIndexOf("{\"ordinal\"", System.StringComparison.Ordinal);
            Apply(a, frame.Substring(0, last) + "{\"ordinal\":" + (count - 1) + "}]}}");
            Assert.IsTrue(a.Objects[45].GetComponentsInChildren<Light>(true).All(x => x.intensity == 3));
            Apply(a, frame);
            var lamps = a.Objects[45].GetComponentsInChildren<Light>(true).Where(x => x.enabled).ToArray();
            Assert.AreEqual(count, lamps.Length);
            Assert.IsTrue(lamps.All(x => x.shadowRadius == 0.5f));
            Assert.IsTrue(lamps.All(x => x.intensity == 9));
        }

        [Test]
        public void LightPlacementsArrayReplaysInPlaceAndShrinksWithoutTouchingUserLights()
        {
            var a = PlacementSession();
            var owner = a.Objects[45];
            var local = new GameObject("Blendity Light 2", typeof(Light));
            local.transform.SetParent(owner.transform, false);
            var rows = FirstLamp + "," + SecondLamp + ",[4,0,0,0,0,1,1,0,0]";
            LightPlacements(a, rows);
            var link = owner.GetComponent<BlendityLink>();
            Assert.AreEqual(3, link.LinkedPlacementLights.Length);
            Assert.IsNull(link.LinkedPlacementLights[0]);
            var lamp = link.LinkedPlacementLights[1];
            Assert.AreEqual(new Vector3(2,3,4), lamp.transform.position);
            Assert.Less(Vector3.Distance(Vector3.right, lamp.transform.forward), .0001f);
            Assert.Less(Vector3.Distance(Vector3.back, lamp.transform.right), .0001f);
            Assert.AreEqual(3, lamp.intensity);
            Assert.AreEqual(7, lamp.range);
            Assert.AreEqual(LightType.Spot, lamp.type);
            Assert.AreEqual(1, a.Objects.Count);
            Assert.AreEqual(4, owner.GetComponentsInChildren<Light>().Length);
            lamp.name = "Renamed light";
            LightPlacements(a, rows);
            Assert.AreSame(lamp, link.LinkedPlacementLights[1]);
            LightPlacements(a, FirstLamp + "," + SecondLamp, "false");
            Assert.IsFalse(lamp.enabled);
            Assert.IsFalse(owner.GetComponent<Light>().enabled);
            Assert.AreEqual(3, owner.GetComponentsInChildren<Light>().Length);
            LightPlacements(a, null);
            Assert.IsTrue(owner.GetComponent<Light>().enabled);
            Assert.AreEqual(2, owner.GetComponentsInChildren<Light>().Length);
            Assert.IsTrue(local.GetComponent<Light>().enabled);
            Assert.IsTrue(lamp == null);
        }

        [Test]
        public void LightPlacementsDisplacedFirstPoseDoesNotMoveSourceAndDeletionKeepsLocalChildren()
        {
            var a = PlacementSession();
            var owner = a.Objects[45];
            LightPlacements(a, SecondLamp + "," + FirstLamp);
            var link = owner.GetComponent<BlendityLink>();
            Assert.IsFalse(owner.GetComponent<Light>().enabled);
            Assert.AreEqual(Vector3.zero, owner.transform.position);
            Assert.AreEqual(2, owner.GetComponentsInChildren<Light>().Count(l => l.enabled));
            var child = link.LinkedPlacementLights[0];
            var user = new GameObject("Sign");
            user.transform.SetParent(child.transform, false);
            Apply(a, "{\"t\":\"delete\",\"id\":45}");
            Assert.IsTrue(user);
            Assert.IsTrue(child == null);
            Assert.IsFalse(a.Objects.ContainsKey(45));
            Assert.IsEmpty(user.transform.root.GetComponentsInChildren<Light>());
        }

        [Test]
        public void LightPlacementsMalformedRowsPreserveTheWholePreviousArray()
        {
            var a = PlacementSession();
            LightPlacements(a, FirstLamp + "," + SecondLamp);
            var owner = a.Objects[45];
            var lamp = owner.GetComponent<BlendityLink>().LinkedPlacementLights[1];
            foreach (string row in new[] { "[]", "null", "[1,2,3]", "[1,2,3,0,0,1,0,0,1]",
                "[1,2,3,0,0,0,1,0,0]", "[1e40,2,3,0,0,1,1,0,0]", "[1,2,3,0,0,1,1,0,0,0]" })
            {
                LightPlacements(a, FirstLamp + "," + row, "false", 1);
                Assert.IsTrue(lamp.enabled);
                Assert.AreEqual(3, lamp.intensity);
                Assert.AreEqual(2, owner.GetComponentsInChildren<Light>().Length);
            }
            LightPlacements(a, "", "false");
            LightPlacements(a, string.Join(",", Enumerable.Repeat(FirstLamp, 1001)));
            LightPlacements(a, FirstLamp, "1");
            Assert.IsTrue(lamp.enabled);
            Assert.AreEqual(2, owner.GetComponentsInChildren<Light>().Length);
        }

        [Test]
        public void LightPlacementsReloadReusesTheSameChildrenAndKeepsLocalChanges()
        {
            var a = PlacementSession();
            var rows = FirstLamp + "," + SecondLamp;
            LightPlacements(a, rows);
            SaveAndReopen();
            a = Session();
            var owner = a.Objects[45];
            var lamp = owner.GetComponent<BlendityLink>().LinkedPlacementLights[1];
            Assert.IsTrue(lamp);
            LightPlacements(a, rows, "true", 5);
            Assert.AreEqual(5, lamp.intensity);
            Assert.AreEqual(2, owner.GetComponentsInChildren<Light>().Length);
            owner.GetComponent<Light>().intensity = 7;
            LightPlacements(a, null);
            Assert.AreEqual(7, owner.GetComponent<Light>().intensity);
            Assert.IsTrue(lamp);
        }

        [Test]
        public void LightPlacementsProtectALocallyEditedChild()
        {
            var a = PlacementSession();
            LightPlacements(a, FirstLamp + "," + SecondLamp);
            var owner = a.Objects[45];
            var lamp = owner.GetComponent<BlendityLink>().LinkedPlacementLights[1];
            lamp.intensity = 11;
            LightPlacements(a, null);
            Assert.IsTrue(lamp);
            Assert.AreEqual(11, lamp.intensity);
            Assert.AreEqual(3, owner.GetComponent<Light>().intensity);
            Apply(a, "{\"t\":\"delete\",\"id\":45}");
            Assert.IsTrue(lamp);
            Assert.AreEqual(11, lamp.intensity);
            Assert.IsNull(lamp.GetComponent<BlendityPart>());
        }

        [UnityEngine.TestTools.UnityTest]
        public System.Collections.IEnumerator MeshBake1677SharesDirectOutputAcrossPagesAndReleasesOnLastRemoval()
        {
            var a = GallerySession();
            MeshLightOwner1676(a, "true");
            LightPlacements(a, FirstLamp + "," + SecondLamp);
            GalleryPages(a, 1);
            var housing = a.Objects[45].GetComponent<BlendityLink>();
            Assert.IsTrue(housing.UsesLinkedBake);
            Assert.AreSame(housing, a.Objects[41].GetComponent<BlendityLink>().BakedDirectLights.Single());
            Assert.IsTrue(housing.LinkedMeshLight.bakingOutput.isBaked);
            Assert.IsTrue(housing.LinkedPlacementLights[1].bakingOutput.isBaked);
            SaveAndReopen();
            // The scene activation pass repairs the mode of the owned color atlas.
            yield return WaitForLightingPass();
            Assert.AreEqual(3, LightmapSettings.lightmaps.Length);
            a = Session();
            housing = a.Objects[45].GetComponent<BlendityLink>();
            Assert.IsTrue(housing.UsesLinkedBake);
            Assert.IsTrue(housing.LinkedPlacementLights[1].bakingOutput.isBaked);
            for (int id = 41; id <= 44; ++id)
            {
                Apply(a, "{\"t\":\"delete\",\"id\":" + id + "}");
                foreach (var lamp in housing.GetComponentsInChildren<Light>())
                    Assert.AreEqual(id != 44, lamp.bakingOutput.isBaked);
            }
            Assert.IsFalse(housing.UsesLinkedBake);
            LightPlacements(a, FirstLamp + "," + SecondLamp, "true", 5);
            Assert.AreEqual(5f, housing.LinkedMeshLight.intensity);
            Assert.AreEqual(5f, housing.LinkedPlacementLights[1].intensity);
        }

        [UnityEngine.TestTools.UnityTest]
        public System.Collections.IEnumerator MeshBake1677ReleasesSurvivingPlacementsAfterSourceRemoval(
            [Values(false, true)] bool replace)
        {
            var a = GallerySession();
            MeshLightOwner1676(a, "true");
            LightPlacements(a, FirstLamp + "," + SecondLamp);
            GalleryPages(a, 1);
            var housing = a.Objects[45].GetComponent<BlendityLink>();
            Assert.IsTrue(housing.UsesLinkedBake && housing.LinkedPlacementLights[1].bakingOutput.isBaked);
            Object.DestroyImmediate(housing.LinkedMeshLight);
            if (replace)
            {
                var local = housing.gameObject.AddComponent<Light>();
                local.intensity = 9;
                local.lightmapBakeType = LightmapBakeType.Baked;
                local.bakingOutput = new LightBakingOutput {
                    isBaked = true, lightmapBakeType = LightmapBakeType.Baked
                };
            }
            SaveAndReopen();
            // Unity can clear transient bakingOutput on scene load. Compare with
            // the actual reopened output before Live Link runs its delayed pass.
            var reloaded = new LiveLinkApplier().Objects[45].GetComponent<Light>();
            var reopenedOutput = reloaded ? reloaded.bakingOutput : default;
            yield return WaitForLightingPass();
            a = Session();
            housing = a.Objects[45].GetComponent<BlendityLink>();
            Assert.IsFalse(housing.LinkedMeshLight);
            Assert.IsFalse(housing.UsesLinkedBake);
            Assert.IsFalse(housing.LinkedPlacementLights[1].bakingOutput.isBaked);
            var remaining = housing.GetComponent<Light>();
            if (!replace)
            {
                Assert.IsFalse(remaining);
                yield break;
            }
            Assert.IsTrue(remaining);
            Assert.AreEqual(9f, remaining.intensity);
            Assert.AreEqual(LightmapBakeType.Baked, remaining.lightmapBakeType);
            Assert.AreEqual(reopenedOutput, remaining.bakingOutput);
        }

        [Test]
        public void MeshBake1677ReleasesUneditedLightsAfterAnArtistChangesOnePlacement()
        {
            var a = GallerySession();
            MeshLightOwner1676(a, "true");
            LightPlacements(a, FirstLamp + "," + SecondLamp + "," + FirstLamp);
            GalleryPages(a, 1);
            var housing = a.Objects[45].GetComponent<BlendityLink>();
            var edited = housing.LinkedPlacementLights[1];
            var sibling = housing.LinkedPlacementLights[2];
            Assert.IsTrue(housing.LinkedMeshLight.bakingOutput.isBaked);
            Assert.IsTrue(edited.bakingOutput.isBaked && sibling.bakingOutput.isBaked);
            edited.intensity = 7;
            var artistOutput = edited.bakingOutput;
            for (int id = 41; id <= 44; ++id)
                Apply(a, "{\"t\":\"delete\",\"id\":" + id + "}");
            Assert.AreEqual(7f, edited.intensity);
            Assert.AreEqual(artistOutput, edited.bakingOutput);
            Assert.IsFalse(housing.LinkedMeshLight.bakingOutput.isBaked);
            Assert.IsFalse(sibling.bakingOutput.isBaked);
        }

        [TestCase("native")]
        [TestCase("replacement")]
        [TestCase("edited")]
        [TestCase("placement")]
        public void MeshBake1677ProtectsLocalLightsEvenWithOverride(string change)
        {
            var a = Session();
            MeshLightOwner1676(a, "true");
            var owner = a.Objects[45];
            if (change != "native") LightPlacements(a, FirstLamp + "," + SecondLamp);
            if (change == "replacement") Object.DestroyImmediate(owner.GetComponent<Light>());
            if (change == "native" || change == "replacement") owner.AddComponent<Light>();
            var light = owner.GetComponent<Light>();
            if (change == "edited") light.shadowBias = .37f;
            if (change == "placement") owner.GetComponent<BlendityLink>().LinkedPlacementLights[1].intensity = 7;
            var valid = typeof(LiveLinkApplier).GetMethod("ValidDirectOwner",
                System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic);
            Assert.IsFalse((bool)valid.Invoke(a, new object[] { 45L, false }));
            Assert.IsFalse((bool)valid.Invoke(a, new object[] { 45L, true }));
            InvokeLighting("SetDirectBake", owner.GetComponent<BlendityLink>(), true);
            Assert.IsFalse(light.bakingOutput.isBaked);
            Assert.IsFalse(owner.GetComponent<BlendityLink>().UsesLinkedBake);
        }

        [Test]
        public void LightPlacementsReceiveAndReleaseTheSameBakeAsTheirSource()
        {
            var a = GallerySession();
            LightPlacements(a, FirstLamp + "," + SecondLamp);
            var owner = a.Objects[45];
            GalleryPages(a, 1);
            foreach (var lamp in owner.GetComponentsInChildren<Light>())
            {
                Assert.IsTrue(lamp.bakingOutput.isBaked);
                Assert.AreEqual(MixedLightingMode.Subtractive, lamp.bakingOutput.mixedLightingMode);
            }
            LightPlacements(a, FirstLamp + "," + SecondLamp + "," + FirstLamp);
            Assert.IsTrue(owner.GetComponent<BlendityLink>().LinkedPlacementLights[2].bakingOutput.isBaked);
            for (int id = 41; id <= 44; ++id)
                Apply(a, "{\"t\":\"delete\",\"id\":" + id + "}");
            foreach (var lamp in owner.GetComponentsInChildren<Light>())
                Assert.IsFalse(lamp.bakingOutput.isBaked);
        }
    }

    public class MeshLightingCopy1677
    {
        [TestCase(false)]
        [TestCase(true)]
        public void MeshBake1677ResetsOnlyLinkedLightingOnTheSavedCopy(bool editPlacement)
        {
            if (!Application.isBatchMode || !System.IO.File.Exists(".blendity-smoke-project"))
                Assert.Ignore("Requires an isolated smoke project.");
            LiveLinkClient.Hold();
            var source = UnityEditor.AssetDatabase.GenerateUniqueAssetPath("Assets/MeshLampSource.unity");
            string destination = null;
            try
            {
                var scene = UnityEditor.SceneManagement.EditorSceneManager.NewScene(
                    UnityEditor.SceneManagement.NewSceneSetup.EmptyScene, UnityEditor.SceneManagement.NewSceneMode.Single);
                var a = new LiveLinkApplier();
                var stream = new LiveLinkStream();
                foreach (string row in new[] {
                    "{'t':'object','id':45,'kind':'mesh','hasLight':true}",
                    "{'t':'light','id':45,'type':'point','sourceEnabled':true,'intensity':3," +
                    "'placements':[[0,0,0,0,0,1,1,0,0],[2,3,4,1,0,0,0,0,-1],[3,2,1,1,0,0,0,0,-1]]}"
                })
                {
                    var bytes = System.Text.Encoding.UTF8.GetBytes(row.Replace((char)39, '"') + "\n");
                    stream.Feed(bytes, bytes.Length);
                    a.Apply(stream.Next());
                }
                var link = a.Objects[45].GetComponent<BlendityLink>();
                var apply = typeof(LiveLinkApplier).GetMethod("SetDirectBake",
                    System.Reflection.BindingFlags.Static | System.Reflection.BindingFlags.NonPublic);
                apply.Invoke(null, new object[] { link, true });
                Assert.IsTrue(link.UsesLinkedBake && link.LinkedMeshLight.bakingOutput.isBaked);
                Assert.IsTrue(link.LinkedPlacementLights[1].bakingOutput.isBaked);
                if (editPlacement) link.LinkedPlacementLights[1].intensity = 7;
                var native = new GameObject("Native", typeof(Light)).AddComponent<BlendityLink>();
                native.Id = 46;
                native.Kind = "mesh";
                native.transform.SetParent(link.transform.parent);
                native.GetComponent<Light>().intensity = 9;
                Assert.IsTrue(UnityEditor.SceneManagement.EditorSceneManager.SaveScene(scene, source));
                var original = System.IO.File.ReadAllBytes(source);
                var copy = typeof(NativeBake).GetMethod("CreateBlendityCopy",
                    System.Reflection.BindingFlags.Static | System.Reflection.BindingFlags.NonPublic);
                // Opening the duplicate can reset transient output before the
                // copy command runs. Capture the artist's state at that boundary.
                LightBakingOutput? openedOutput = null;
                void CaptureOutput(UnityEngine.SceneManagement.Scene opened, UnityEditor.SceneManagement.OpenSceneMode mode)
                {
                    var owner = opened.GetRootGameObjects()
                        .SelectMany(root => root.GetComponentsInChildren<BlendityLink>(true)).Single(item => item.Id == 45);
                    openedOutput = owner.LinkedPlacementLights[1].bakingOutput;
                }
                UnityEditor.SceneManagement.EditorSceneManager.sceneOpened += CaptureOutput;
                try { destination = ((UnityEngine.SceneManagement.Scene)copy.Invoke(null, null)).path; }
                finally { UnityEditor.SceneManagement.EditorSceneManager.sceneOpened -= CaptureOutput; }
                CollectionAssert.AreEqual(original, System.IO.File.ReadAllBytes(source));
                a = new LiveLinkApplier();
                link = a.Objects[45].GetComponent<BlendityLink>();
                Assert.IsFalse(link.UsesLinkedBake);
                Assert.IsFalse(link.LinkedMeshLight.bakingOutput.isBaked);
                Assert.AreEqual(3f, link.LinkedMeshLight.intensity);
                Assert.IsTrue(openedOutput.HasValue);
                if (editPlacement) Assert.AreEqual(openedOutput.Value, link.LinkedPlacementLights[1].bakingOutput);
                else Assert.IsFalse(link.LinkedPlacementLights[1].bakingOutput.isBaked);
                Assert.AreEqual(editPlacement ? 7f : 3f, link.LinkedPlacementLights[1].intensity);
                Assert.IsFalse(link.LinkedPlacementLights[2].bakingOutput.isBaked);
                Assert.AreEqual(9f, a.Objects[46].GetComponent<Light>().intensity);
                Assert.IsTrue(string.IsNullOrEmpty(a.Objects[46].GetComponent<BlendityLink>().LightingCopyStamp));
                apply.Invoke(null, new object[] { link, true });
                Assert.AreEqual(!editPlacement, link.LinkedMeshLight.bakingOutput.isBaked);
            }
            finally
            {
                UnityEditor.SceneManagement.EditorSceneManager.NewScene(
                    UnityEditor.SceneManagement.NewSceneSetup.EmptyScene, UnityEditor.SceneManagement.NewSceneMode.Single);
                if (destination != null) UnityEditor.AssetDatabase.DeleteAsset(destination);
                UnityEditor.AssetDatabase.DeleteAsset(source);
            }
        }
    }
}
