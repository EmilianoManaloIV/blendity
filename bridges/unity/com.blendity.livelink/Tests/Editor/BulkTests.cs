// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.IO;
using System.Linq;
using System.Text;
using System.Reflection;
using NUnit.Framework;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Blendity.LiveLink.Tests
{
    public class LightingCopyTests
    {
        [Test]
        public void AutomaticOverrideOnlyReplacesValidatedBakesInTheSelectedScene()
        {
            if (!Application.isBatchMode || !File.Exists(".blendity-smoke-project"))
                Assert.Ignore("Requires an isolated smoke project.");
            LiveLinkClient.Hold();
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            string path = AssetDatabase.GenerateUniqueAssetPath("Assets/AutoOverrideTest.unity");
            Assert.IsTrue(EditorSceneManager.SaveScene(scene, path));
            try { ReplayTests.CheckAutomaticOverride(scene); }
            finally
            {
                EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
                AssetDatabase.DeleteAsset(path);
            }
        }

        [Test]
        public void LightingCopyIsolatesMeshAssetsAndRespectsLocalLightEdits()
        {
            if (!Application.isBatchMode || !File.Exists(".blendity-smoke-project"))
                Assert.Ignore("Requires an isolated smoke project.");
            LiveLinkClient.Hold();
            string source = AssetDatabase.GenerateUniqueAssetPath("Assets/LightingCopySource.unity");
            string destination = null;
            try
            {
                var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
                var mesh = new GameObject("Mesh", typeof(MeshFilter), typeof(MeshRenderer)).AddComponent<BlendityLink>();
                mesh.Id = 1;
                mesh.Kind = "mesh";
                mesh.SetMeshAssetGuid(0, "source-mesh");
                mesh.GetComponent<MeshRenderer>().lightmapScaleOffset = Vector4.one;
                var lamp = new GameObject("Lamp", typeof(Light)).AddComponent<BlendityLink>();
                var root = new GameObject(LiveLinkApplier.RootName).transform;
                mesh.transform.SetParent(root);
                lamp.transform.SetParent(root);
                lamp.Id = 2;
                lamp.Kind = "light";
                Assert.IsTrue(EditorSceneManager.SaveScene(scene, source));
                byte[] original = File.ReadAllBytes(source);
                var method = typeof(NativeBake).GetMethod("CreateBlendityCopy", BindingFlags.Static | BindingFlags.NonPublic);
                var copy = (UnityEngine.SceneManagement.Scene)method.Invoke(null, null);
                Assert.AreNotEqual(source, copy.path);
                destination = copy.path;
                CollectionAssert.AreEqual(original, File.ReadAllBytes(source));
                var a = new LiveLinkApplier();
                var linked = a.Objects[1].GetComponent<BlendityLink>();
                Assert.IsTrue(string.IsNullOrEmpty(linked.MeshAssetGuid(0)));
                Assert.AreEqual(new Vector4(1,1,0,0), linked.GetComponent<MeshRenderer>().lightmapScaleOffset);
                var light = a.Objects[2].GetComponent<Light>();
                var stream = new LiveLinkStream();
                var data = Encoding.UTF8.GetBytes("{\"t\":\"light\",\"id\":2,\"intensity\":3}\n");
                stream.Feed(data, data.Length);
                a.Apply(stream.Next());
                Assert.AreEqual(3f, light.intensity);
                light.intensity = 5;
                stream.Feed(data, data.Length);
                a.Apply(stream.Next());
                Assert.AreEqual(5f, light.intensity);
            }
            finally
            {
                EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
                if (!string.IsNullOrEmpty(destination)) AssetDatabase.DeleteAsset(destination);
                AssetDatabase.DeleteAsset(source);
            }
        }
    }

    public partial class ReplayTests
    {
        static LiveLinkApplier ProbeSession()
        {
            var a = new LiveLinkApplier();
            var hello = (byte[])typeof(LiveLinkApplier).GetMethod("Hello", BindingFlags.NonPublic | BindingFlags.Instance)
                .Invoke(a, null);
            foreach (string capability in new[] { "lighting126=1", "lights=1", "probes=1" })
                StringAssert.Contains(capability, Encoding.UTF8.GetString(hello));
            Apply(a, ("{'t':'ll125','v':1,'ready':true,'peer':'" + a.Peer +
                "','scene':'room','session':'s'}").Replace('\'','"'));
            Apply(a, "{\"t\":\"object\",\"id\":42,\"kind\":\"empty\"}");
            return a;
        }

        static void GroupFrame(LiveLinkApplier a, int revision, string fields)
        {
            Apply(a, ("{'t':'ll125_lights','v':1,'feature':'lights','peer':'" + a.Peer +
                "','scene':'room','session':'s','owner':'42','revision':'" + revision +
                "','body':{'type':'probe_group'," + fields + "}}").Replace('\'','"'));
        }

        [Test]
        public void GroupPreservesWorldPositionsAndRejectsStaleOrMalformedReplacements()
        {
            var a = ProbeSession();
            var owner = a.Objects[42];
            owner.transform.position = Vector3.right;
            owner.transform.localScale = Vector3.one * 2;
            GroupFrame(a, 2, "'positions':[[1,2,0],[3,0,0]],'enabled':false,'dering':{'mode':2,'width':4}");
            var group = owner.GetComponent<LightProbeGroup>();
            Assert.AreEqual(owner.GetComponent<BlendityLink>().LinkedProbeGroup, group);
            Assert.IsFalse(group.enabled);
            Assert.IsTrue(group.dering);
            GroupFrame(a, 1, "'retire':true");
            GroupFrame(a, 3, "'positions':[[1,2]]");
            GroupFrame(a, 3, "'positions':[[2,2,2]],'sh':[[1]]");
            GroupFrame(a, 3, "'positions':[],'dering':{'mode':1,'width':17}");
            GroupFrame(a, 3, "'positions':[],'enabled':1");
            GroupFrame(a, 3, "'positions':[],'create_native':false");
            CollectionAssert.AreEqual(new[] { Vector3.up, Vector3.right }, group.probePositions);
            GroupFrame(a, 3, "'positions':[]");
            Assert.IsEmpty(group.probePositions);
            Assert.IsTrue(group.enabled);
            GroupFrame(a, 4, "'retire':true");
            GroupFrame(a, 3, "'positions':[[0,0,0]]");
            Assert.IsFalse(owner.GetComponent<LightProbeGroup>());
        }

        [Test]
        public void ImportedGroupCannotReplaceAnEditedOrSubstitutedUnityGroup()
        {
            var a = ProbeSession();
            var owner = a.Objects[42];
            GroupFrame(a, 1, "'positions':[[0,0,0]]");
            var group = owner.GetComponent<LightProbeGroup>();
            group.probePositions = new[] { Vector3.forward };
            GroupFrame(a, 2, "'positions':[]");
            GroupFrame(a, 3, "'retire':true");
            CollectionAssert.AreEqual(new[] { Vector3.forward }, group.probePositions);
            UnityEngine.Object.DestroyImmediate(group);
            GroupFrame(a, 4, "'positions':[[1,2,3]]");
            Assert.IsFalse(owner.GetComponent<LightProbeGroup>());
            var replacement = owner.AddComponent<LightProbeGroup>();
            GroupFrame(a, 5, "'retire':true");
            Assert.IsTrue(replacement);
        }

        [TestCase(false)]
        [TestCase(true)]
        public void ReopenedProbeGroupAcceptsUpdatesOnlyWhenStillUnedited(bool edited)
        {
            var a = ProbeSession();
            GroupFrame(a, 1, "'positions':[[1,0,0]],'dering':{'mode':1,'width':4}");
            var group = a.Objects[42].GetComponent<LightProbeGroup>();
            Assert.IsTrue(group);
            if (edited) group.probePositions = new[] { Vector3.forward };
            SaveAndReopen();

            var reopened = testScene.GetRootGameObjects().SelectMany(root =>
                root.GetComponentsInChildren<LightProbeGroup>(true)).Single();
            var link = reopened.GetComponent<BlendityLink>();
            Assert.AreEqual(42, link.Id);
            Assert.AreEqual(reopened, link.LinkedProbeGroup);
            CollectionAssert.AreEqual(new[] { Vector3.right }, link.LinkedProbePositions);
            Assert.IsTrue(reopened.dering);
            a = ProbeSession();
            Assert.AreEqual(reopened.gameObject, a.Objects[42]);
            GroupFrame(a, 2, "'positions':[[0,1,0]],'enabled':false");
            Assert.AreEqual(reopened, a.Objects[42].GetComponents<LightProbeGroup>().Single());
            CollectionAssert.AreEqual(new[] { edited ? Vector3.forward : Vector3.up }, reopened.probePositions);
            Assert.AreEqual(edited, reopened.enabled);
            Assert.AreEqual(edited, reopened.dering);
        }

        [Test]
        public void GroupPreviewUsesWindowedRgbAndHonorsTransferPolicy()
        {
            var a = ProbeSession();
            var field = typeof(LiveLinkApplier).GetField("pendingSH", BindingFlags.Instance | BindingFlags.NonPublic);
            string packet = "'positions':[[0,1,2]],'dering':{'mode':1,'width':4},'sh':[[" +
                string.Join(",", Enumerable.Range(1, 27)) + "]]";
            GroupFrame(a, 1, packet);
            var sh = (UnityEngine.Rendering.SphericalHarmonicsL2[])field.GetValue(a);
            Assert.AreEqual(.282095f, sh[0][0, 0], .00001f);
            Assert.AreEqual(27 * .546274f * .5f, sh[0][2, 8], .00001f);
            GroupFrame(a, 2, packet + ",'transfer':false");
            Assert.IsNull(field.GetValue(a));
        }

        internal static void CheckAutomaticOverride(UnityEngine.SceneManagement.Scene scene)
        {
            const BindingFlags flags = BindingFlags.NonPublic | BindingFlags.Static;
            var set = typeof(LiveLinkApplier).GetMethod("SetOverride", flags);
            var enabled = typeof(LiveLinkApplier).GetMethod("OverrideEnabled", flags);
            Assert.IsFalse((bool)enabled.Invoke(null, new object[] { scene }));
            var a = Session();
            Apply(a, "{\"t\":\"object\",\"id\":42,\"kind\":\"mesh\",\"static\":true}");
            ApplyMesh(a, 42);
            var go = a.Objects[42];
            var link = go.GetComponent<BlendityLink>();
            var target = go.GetComponent<MeshRenderer>();
            target.lightmapScaleOffset = Vector4.one;
            AtlasPacket(a, 1, 2, true);
            Assert.IsFalse(link.BakedPage);
            try
            {
                set.Invoke(null, new object[] { scene, true });
                Assert.IsTrue((bool)enabled.Invoke(null, new object[] { scene }));
                AtlasPacket(a, 2, 2, true, true);
                Assert.AreEqual(Vector4.one, target.lightmapScaleOffset);
                Assert.IsFalse(link.BakedPage);
                AtlasPacket(a, 3, 2, true);
                Assert.IsEmpty(Diagnostic(a));
                Assert.AreEqual(2, link.BakedPage.GetPixel(0,0).r);
                Assert.AreEqual(new Vector4(1,1,0,0), target.lightmapScaleOffset);
                target.lightmapScaleOffset = Vector4.one;
                AtlasPacket(a, 4, 3, false);
                Assert.AreEqual(3, link.BakedPage.GetPixel(0,0).r);
                set.Invoke(null, new object[] { scene, false });
                target.lightmapScaleOffset = Vector4.one;
                AtlasPacket(a, 5, 4, false);
                Assert.AreEqual(3, link.BakedPage.GetPixel(0,0).r);
                Assert.AreEqual(Vector4.one, target.lightmapScaleOffset);
            }
            finally { set.Invoke(null, new object[] { scene, false }); }
        }

        static LiveLinkApplier Session()
        {
            var a = new LiveLinkApplier();
            var hello = (byte[])typeof(LiveLinkApplier).GetMethod("Hello", BindingFlags.NonPublic | BindingFlags.Instance)
                .Invoke(a, null);
            StringAssert.Contains("assets=1", Encoding.UTF8.GetString(hello));
            StringAssert.Contains("atlas=1", Encoding.UTF8.GetString(hello));
            Apply(a, ("{'t':'ll125','v':1,'ready':true,'peer':'" + a.Peer +
                "','scene':'room','session':'s'}").Replace('\'','"'));
            return a;
        }

        static void Bulk(LiveLinkApplier a, string feature, int revision, string body,
                         byte[] attachment, bool corrupt = false, bool partial = false)
        {
            string owner = feature == "assets" ? "42" : "0";
            string key = feature == "assets" ? "assets/42" : "atlas";
            string binding = ",'peer':'" + a.Peer + "','scene':'room','session':'" + a.Session + "'";
            var header = "{'t':'ll125_" + feature + "','v':1,'version':1,'feature':'" + feature + "'" + binding +
                ",'owner':'" + owner + "','revision':'" + revision + "','body':" + body + "}\n";
            var bytes = Encoding.UTF8.GetBytes(header.Replace('\'','"')).Concat(attachment).ToArray();
            uint crc = uint.MaxValue;
            foreach (byte b in bytes)
            {
                crc ^= b;
                for (int i = 0; i < 8; i++) crc = (crc >> 1) ^ ((crc & 1) == 0 ? 0u : 0xedb88320u);
            }
            if (corrupt) crc ^= 1;
            int half = bytes.Length / 2;
            foreach (int at in new[] { 0, half })
            {
                int count = at == 0 ? half : bytes.Length - half;
                string frame = "{'t':'ll125_chunk'" + binding + ",'key':'" + key + "','rev':'" + revision +
                    "','offset':" + at + ",'raw':" + count + ",'total':" + bytes.Length +
                    ",'crc':" + ~crc + ",'codec':'raw','bin':" + count + "}";
                Apply(a, frame.Replace('\'','"'), bytes.Skip(at).Take(count).ToArray());
                if (partial) break;
            }
        }

        static string Diagnostic(LiveLinkApplier a) => (string)typeof(LiveLinkApplier)
            .GetProperty("Report", BindingFlags.Instance | BindingFlags.NonPublic).GetValue(a);

        static string Hex(byte[] bytes) => BitConverter.ToString(bytes).Replace("-", "").ToLowerInvariant();

        static string AssetBody(bool create, bool replaceMaterial = false)
        {
            const string surface = "{'ll125_surface':{'version':1,'alpha':0,'roughness':0.25,'base':[1,1,1]," +
                "'maps':[{'srgb':true,'component':0,'uv':0,'radians':0}]},'channels':[0]}";
            var tex = Encoding.ASCII.GetBytes("1 1 1\n").Concat(new byte[] { 255, 128, 0, 255 }).ToArray();
            var material = "{'id':'" + (replaceMaterial ? "4" : "2") + "','kind':'material','hex':'" +
                Hex(Encoding.UTF8.GetBytes(surface.Replace('\'','"'))) + "'}";
            string items = replaceMaterial ? material : !create ? "" :
                "{'id':'1','kind':'geometry','hex':'" + Hex(TwoSubmeshes()) + "'}," +
                material + "," +
                "{'id':'3','kind':'texture','hex':'" + Hex(tex) + "'}";
            var id = replaceMaterial ? "4" : "2";
            return "{'remove':false,'changed':1,'invalidated':0,'triggers':false," +
                "'world':[1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1],'material_keys':['" + id + "/3','" + id + "/3']," +
                "'ids':['1','" + id + "','3','" + id + "','3'],'create':[" + items + "],'retire':[" +
                (replaceMaterial ? "'2'" : "") + "]}";
        }

        [Test]
        public void BulkAssetsReplaceUntouchedMaterialOnBothSlots()
        {
            var a = Session();
            MakeObject(a, 42, "Owner");
            var renderer = a.Objects[42].GetComponent<MeshRenderer>();
            Bulk(a, "assets", 1, AssetBody(true), Array.Empty<byte>());
            Assert.IsEmpty(Diagnostic(a));
            var first = renderer.sharedMaterial;
            Assert.AreEqual(1, first.mainTexture.width);
            Bulk(a, "assets", 2, AssetBody(false), Array.Empty<byte>());
            Assert.IsEmpty(Diagnostic(a));
            Assert.AreSame(first, renderer.sharedMaterial);
            Bulk(a, "assets", 3, AssetBody(false, replaceMaterial:true), Array.Empty<byte>());
            Assert.IsEmpty(Diagnostic(a));
            Assert.IsTrue(renderer.sharedMaterial && renderer.sharedMaterial != first);
            Assert.AreSame(renderer.sharedMaterial, renderer.sharedMaterials[1]);
        }

        [Test]
        public void BulkAssetsKeepLocallyAssignedTexture()
        {
            var a = Session();
            MakeObject(a, 42, "Owner");
            var renderer = a.Objects[42].GetComponent<MeshRenderer>();
            Bulk(a, "assets", 1, AssetBody(true), Array.Empty<byte>());
            Assert.IsEmpty(Diagnostic(a));
            var first = renderer.sharedMaterial;
            var source = first.mainTexture;
            var local = new Texture2D(2, 2);
            try
            {
                first.mainTexture = local;
                Bulk(a, "assets", 3, AssetBody(false, replaceMaterial:true), Array.Empty<byte>());
                StringAssert.Contains("local", Diagnostic(a));
                Assert.AreSame(first, renderer.sharedMaterial);
                Assert.AreSame(local, first.mainTexture);
            }
            finally
            {
                first.mainTexture = source;
                UnityEngine.Object.DestroyImmediate(local);
            }
        }

        [Test]
        public void BulkAssetsRejectIncompleteAndSupersededRevisionsAndPreserveNativeSlots()
        {
            var a = Session();
            MakeObject(a, 42, "Owner");
            var renderer = a.Objects[42].GetComponent<MeshRenderer>();
            var original = renderer.sharedMaterial;
            Bulk(a, "assets", 1, AssetBody(true), Array.Empty<byte>(), partial:true);
            Assert.AreSame(original, renderer.sharedMaterial);
            Apply(a, "{\"t\":\"sync\"}");
            Apply(a, "{\"t\":\"material\",\"key\":2,\"name\":\"Floor\",\"gltf\":{}}");
            MakeObject(a, 42, "Owner");
            Apply(a, "{\"t\":\"sync_end\"}");
            Assert.IsTrue(renderer.sharedMaterials[1]);
            Bulk(a, "assets", 2, AssetBody(true), Array.Empty<byte>(), corrupt:true);
            Assert.AreSame(original, renderer.sharedMaterial);
            var identity = renderer.GetComponent<BlendityLink>();
            identity.Id = 99;
            Bulk(a, "assets", 3, AssetBody(true), Array.Empty<byte>());
            Assert.IsFalse(renderer.GetComponent<MeshFilter>().sharedMesh);
            StringAssert.Contains("Missing static renderer", Diagnostic(a));
            identity.Id = 42;
            Bulk(a, "assets", 3, AssetBody(true), Array.Empty<byte>());
            Assert.IsEmpty(Diagnostic(a));
            var applied = renderer.sharedMaterial;
            Assert.IsTrue(applied && applied != original);
            Assert.AreSame(applied, renderer.sharedMaterials[1]);
            Assert.IsNotEmpty(MeshGuid(renderer.GetComponent<MeshFilter>().sharedMesh));
            Assert.AreEqual(.75f, applied.GetFloat(a.Pipeline == "builtin" ? "_Glossiness" : "_Smoothness"), .001f);
            Assert.AreEqual(1, applied.mainTexture.width);
            // The relay omits legacy materials (slot 0), while production supplies them (slot 1).
            ApplyMesh(a, 42);
            Assert.AreSame(applied, renderer.sharedMaterials[0]);
            Assert.AreSame(applied, renderer.sharedMaterials[1]);
            Bulk(a, "assets", 2, AssetBody(false), Array.Empty<byte>());
            StringAssert.Contains("Stale", Diagnostic(a));
            Bulk(a, "assets", 4, AssetBody(false), Array.Empty<byte>());
            Assert.IsEmpty(Diagnostic(a));
            Assert.AreSame(applied, renderer.sharedMaterial);
            var mesh = renderer.GetComponent<MeshFilter>().sharedMesh;
            var originalUV = mesh.uv;
            var changedUV = mesh.uv;
            changedUV[0] += Vector2.one;
            mesh.uv = changedUV;
            Bulk(a, "assets", 5, AssetBody(false), Array.Empty<byte>());
            StringAssert.Contains("geometry", Diagnostic(a));
            mesh.uv = originalUV;
            applied.SetFloat("_Metallic", .4f);
            EditorUtility.SetDirty(applied);
            Bulk(a, "assets", 5, AssetBody(false), Array.Empty<byte>());
            Assert.IsEmpty(Diagnostic(a));
            Bulk(a, "assets", 6, AssetBody(false, replaceMaterial:true), Array.Empty<byte>());
            StringAssert.Contains("local", Diagnostic(a));
            Assert.AreSame(applied, renderer.sharedMaterial);
            Assert.AreEqual(.4f, applied.GetFloat("_Metallic"), .001f);
            var local = new Material(applied);
            renderer.sharedMaterial = local;
            Bulk(a, "assets", 6, AssetBody(false), Array.Empty<byte>());
            StringAssert.Contains("local", Diagnostic(a));
            Assert.AreSame(local, renderer.sharedMaterial);
            float priorMetallic = applied.GetFloat("_Metallic");
            ApplyMesh(a, 42);
            Assert.AreEqual(priorMetallic, applied.GetFloat("_Metallic"), .001f);
            Assert.AreSame(local, renderer.sharedMaterials[0]);
            Assert.AreSame(applied, renderer.sharedMaterials[1]);
            Apply(a, "{\"t\":\"material\",\"key\":2,\"name\":\"Floor\",\"gltf\":{\"pbrMetallicRoughness\":{\"metallicFactor\":0.7}}}");
            Assert.AreSame(local, renderer.sharedMaterials[0]);
            Assert.AreNotSame(applied, renderer.sharedMaterials[1]);
            Assert.AreEqual(.7f, renderer.sharedMaterials[1].GetFloat("_Metallic"), .001f);
            UnityEngine.Object.DestroyImmediate(local);
        }

        static void AtlasPacket(LiveLinkApplier a, int revision, float red, bool corners, bool wrong = false)
        {
            var mesh = a.Objects[42].GetComponent<MeshFilter>().sharedMesh;
            using var stream = new MemoryStream();
            using var writer = new BinaryWriter(stream);
            writer.Write(Encoding.ASCII.GetBytes("BAP1"));
            writer.Write(1); writer.Write(1); writer.Write(0);
            writer.Write(new byte[32]);
            writer.Write(red); writer.Write(0f); writer.Write(0f);
            ulong hash = 14695981039346656037UL;
            foreach (byte b in stream.ToArray()) hash = unchecked((hash ^ b) * 1099511628211UL);
            writer.Write(Encoding.ASCII.GetBytes("BAB1"));
            writer.Write(hash); writer.Write(2UL);
            ulong placement = unchecked(0x9E3779B97F4A7C15UL + 0x632BE59BD9B4E019UL);
            foreach (float n in new float[]{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1})
            {
                placement = unchecked((placement ^ (n == 1 ? 0x3f800000u : 0u)) * 1099511628211UL);
                placement ^= placement >> 29;
            }
            writer.Write(placement); writer.Write(3UL);
            foreach (float f in new float[]{8,1,1,0,0}) writer.Write(f);
            if (corners)
                foreach (int i in mesh.triangles)
                {
                    var v = mesh.vertices[i];
                    writer.Write(i); writer.Write(i);
                    writer.Write(wrong ? 99 : v.x); writer.Write(v.y); writer.Write(v.z);
                    writer.Write(.1f - v.x * .2f); writer.Write(.1f + v.y * .2f);
                }
            string body = "{'pages':[{'id':'" + hash + "','size':60}],'bindings':[{'owner':'42','size':56}]," +
                "'corners':[" + (corners ? "{'owner':'42','size':168}" : "") + "],'clears':[],'directLights':[]}";
            Bulk(a, "atlas", revision, body, stream.ToArray());
        }

        static void AssertAtlasPage(Texture2D expected, MeshRenderer renderer, float red)
        {
            // On first import Unity can return a second managed wrapper for the
            // same native texture through LightmapSettings. Check the asset itself.
            var actual = LightmapSettings.lightmaps[renderer.lightmapIndex].lightmapColor;
            Assert.IsTrue(expected && actual);
            Assert.IsTrue(expected == actual);
#if UNITY_6000_5_OR_NEWER
            Assert.AreEqual(expected.GetEntityId(), actual.GetEntityId());
#else
            Assert.AreEqual(expected.GetInstanceID(), actual.GetInstanceID());
#endif
            Assert.IsTrue(AssetDatabase.TryGetGUIDAndLocalFileIdentifier(expected, out string guid, out long local));
            Assert.IsTrue(AssetDatabase.TryGetGUIDAndLocalFileIdentifier(actual, out string actualGuid, out long actualLocal));
            Assert.AreEqual(guid, actualGuid);
            Assert.AreEqual(local, actualLocal);
            var disk = AssetDatabase.LoadMainAssetAtPath(AssetDatabase.GetAssetPath(expected)) as Texture2D;
            Assert.IsTrue(disk && disk == expected);
            Assert.AreEqual(new Color(red, 0, 0, 1), actual.GetPixel(0, 0));
            CollectionAssert.AreEqual(expected.GetRawTextureData(), actual.GetRawTextureData());
        }

        [Test]
        public void BulkAtlasChecksPlacementAndCornersBeforeApplicationAndSupportsDeltaAndUndo()
        {
            var a = Session();
            Apply(a, "{\"t\":\"object\",\"id\":42,\"kind\":\"mesh\",\"static\":true}");
            ApplyMesh(a, 42);
            var go = a.Objects[42];
            var link = go.GetComponent<BlendityLink>();
            var mesh = go.GetComponent<MeshFilter>().sharedMesh;
            var guid = MeshGuid(mesh);
            AtlasPacket(a, 1, 2, true, true);
            Assert.IsFalse(link.BakedPage);
            Assert.IsEmpty(mesh.uv2);
            var target = go.GetComponent<MeshRenderer>();
            target.lightmapScaleOffset = Vector4.one;
            AtlasPacket(a, 2, 2, true);
            Assert.IsFalse(link.BakedPage);
            Assert.AreEqual(Vector4.one, target.lightmapScaleOffset);
            target.lightmapScaleOffset = new Vector4(1, 1, 0, 0);
            AtlasPacket(a, 2, 2, true);
            Assert.IsEmpty(Diagnostic(a));
            Assert.AreEqual(2, link.BakedPage.GetPixel(0,0).r);
            Assert.AreEqual(mesh.vertexCount, mesh.uv2.Length);
            Assert.AreEqual(guid, MeshGuid(mesh));
            // The legacy stream can bind a new page before the atlas delta arrives.
            // The old assignment must survive even when the delta is rejected below.
            var previous = link.BakedPage;
            AssertAtlasPage(previous, target, 2);
            Apply(a, @"{""t"":""lightmap"",""page"":""73"",""width"":1,""height"":1,""bin"":12}", new byte[12]);
            Apply(a, @"{""t"":""lightmapbind"",""id"":42,""page"":""73"",""binding"":""late""}");
            Assert.AreSame(previous, link.BakedPage);
            AssertAtlasPage(previous, target, 2);
            go.transform.position = Vector3.one;
            AtlasPacket(a, 3, 3, false);
            Assert.AreEqual(2, link.BakedPage.GetPixel(0,0).r);
            Assert.AreSame(previous, link.BakedPage);
            AssertAtlasPage(previous, target, 2);
            go.transform.position = Vector3.zero;
            AtlasPacket(a, 4, 3, false);
            Assert.IsEmpty(Diagnostic(a));
            Assert.AreEqual(3, link.BakedPage.GetPixel(0,0).r);
            var updated = link.BakedPage;
            AssertAtlasPage(updated, target, 3);
            AtlasPacket(a, 2, 2, true);
            Assert.IsTrue(updated == link.BakedPage);
            AssertAtlasPage(updated, target, 3);
            Assert.AreEqual(3, link.BakedPage.GetPixel(0,0).r);
            Bulk(a, "atlas", 5, "{'pages':[],'bindings':[],'corners':[],'clears':['42'],'directLights':[]}", Array.Empty<byte>());
            Assert.IsFalse(link.BakedPage);
            Undo.PerformUndo();
            Assert.AreEqual(3, link.BakedPage.GetPixel(0,0).r);
            Assert.IsTrue(updated == link.BakedPage);
            AssertAtlasPage(updated, go.GetComponent<MeshRenderer>(), 3);
            Undo.PerformUndo();
            Assert.AreEqual(2, link.BakedPage.GetPixel(0,0).r);
            var renderer = go.GetComponent<MeshRenderer>();
            Assert.IsTrue(previous == link.BakedPage);
            AssertAtlasPage(previous, renderer, 2);
            renderer.lightmapScaleOffset = Vector4.one;
            AtlasPacket(a, 5, 4, true);
            Assert.AreEqual(2, link.BakedPage.GetPixel(0,0).r);
            Assert.AreEqual(Vector4.one, renderer.lightmapScaleOffset);
        }
    }
}
