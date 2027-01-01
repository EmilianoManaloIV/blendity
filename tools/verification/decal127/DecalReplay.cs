// SPDX-License-Identifier: GPL-2.0-or-later
using System.IO;
using System.Linq;
using NUnit.Framework;
using UnityEngine;

namespace Blendity.LiveLink.Tests
{
    public partial class ReplayTests
    {
        static void DecalFrames(LiveLinkApplier applier, string name)
        {
            var stream = new LiveLinkStream();
            var data = File.ReadAllBytes(ProjectFile(name));
            stream.Feed(data, data.Length);
            LiveLinkMessage frame;
            while ((frame = stream.Next()) != null) applier.Apply(frame);
        }

        static void InspectDecal(GameObject obj, bool overlay, int side, bool moved = false)
        {
            var mesh = obj.GetComponent<MeshFilter>().sharedMesh;
            Assert.AreEqual(12, mesh.triangles.Length);
            Assert.AreEqual(6, mesh.uv.Length);
            if (!overlay) Assert.AreEqual(6, mesh.uv2.Length);
            Assert.IsNull(obj.GetComponent<Collider>());
            var mat = obj.GetComponent<MeshRenderer>().sharedMaterial;
            Assert.AreEqual(overlay ? 2f : 0f, mat.GetFloat("_Mode"));
            var image = mat.mainTexture as Texture2D;
            Assert.NotNull(image);
            Assert.AreEqual(side, image.width);
            if (side == 16)
            {
                Assert.Greater(image.GetPixel(moved ? 12 : 3, 11).r, .9f);
                Assert.AreEqual(overlay ? .5f : 1f, image.GetPixel(7, 9).a, .01f);
                if (overlay) Assert.AreEqual(0f, image.GetPixel(12, 11).a);
                else Assert.Less(image.GetPixel(moved ? 3 : 12, 11).r, .2f);
            }
            else Assert.Less(image.GetPixel(3, 3).r, .2f);
        }

        [System.Serializable]
        sealed class RestoredMaterial
        {
            public string name;
            public float[] color;
            public float metallic;
            public float roughness;
            public int side;
            public int[] rgba;
        }

        [System.Serializable]
        sealed class DecalCapture
        {
            public long overlay;
            public long host;
            public RestoredMaterial restored;
        }

        static void CheckRestored(GameObject host, RestoredMaterial expected)
        {
            if (expected == null || expected.color == null) return;
            var mat = host.GetComponent<MeshRenderer>().sharedMaterial;
            Assert.NotNull(mat);
            if (expected.side > 0)
            {
                var image = mat.mainTexture as Texture2D;
                Assert.NotNull(image);
                Assert.AreEqual(expected.side, image.width);
                Assert.AreEqual(expected.side, image.height);
                var rgba = expected.rgba;
                var pixel = new Color32((byte)rgba[0], (byte)rgba[1], (byte)rgba[2], (byte)rgba[3]);
                Assert.IsTrue(image.GetPixels32().All(p => p.Equals(pixel)), "restored host pixels");
            }
            else Assert.IsNull(mat.mainTexture, "host composite removed");
            Assert.AreEqual(0f, mat.GetFloat("_Mode"));
            var c = expected.color;
            var color = new Color(c[0], c[1], c[2], c[3]).gamma;
            for (int i = 0; i < 4; i++)
                Assert.AreEqual(color[i], mat.color[i], .0001f);
            Assert.AreEqual(expected.metallic, mat.GetFloat("_Metallic"), .0001f);
            Assert.AreEqual(1f - expected.roughness, mat.GetFloat("_Glossiness"), .0001f);
        }

        static void RenderDecal(GameObject obj, string name)
        {
            if (System.Environment.GetEnvironmentVariable("BLENDITY_DECAL_HEADLESS") == "1") return;
            var cameraObject = new GameObject("Decal inspection camera");
            var lightObject = new GameObject("Decal inspection lamp");
            var target = new RenderTexture(360, 360, 24);
            var image = new Texture2D(360, 360, TextureFormat.RGBA32, false);
            var previous = RenderTexture.active;
            var ambient = RenderSettings.ambientLight;
            var ambientMode = RenderSettings.ambientMode;
            try
            {
                RenderSettings.ambientMode = UnityEngine.Rendering.AmbientMode.Flat;
                RenderSettings.ambientLight = Color.gray * .15f;
                var mesh = obj.GetComponent<MeshFilter>().sharedMesh;
                var normal = obj.transform.TransformDirection(mesh.normals[0]);
                var center = obj.transform.TransformPoint(mesh.bounds.center);
                var camera = cameraObject.AddComponent<Camera>();
                camera.transform.position = center + normal * 5;
                camera.transform.rotation = Quaternion.LookRotation(-normal, Vector3.up);
                camera.orthographic = true;
                camera.orthographicSize = mesh.bounds.extents.magnitude * 1.1f;
                camera.clearFlags = CameraClearFlags.SolidColor;
                camera.backgroundColor = Color.gray;
                camera.targetTexture = target;
                var light = lightObject.AddComponent<Light>();
                light.type = LightType.Directional;
                light.intensity = .45f;
                light.transform.rotation = camera.transform.rotation;
                camera.Render();
                RenderTexture.active = target;
                image.ReadPixels(new Rect(0, 0, 360, 360), 0, 0);
                image.Apply();
                File.WriteAllBytes(ProjectFile(name + ".png"), image.EncodeToPNG());
            }
            finally
            {
                RenderSettings.ambientMode = ambientMode;
                RenderSettings.ambientLight = ambient;
                RenderTexture.active = previous;
                Object.DestroyImmediate(cameraObject);
                Object.DestroyImmediate(lightObject);
                target.Release();
                Object.DestroyImmediate(target);
                Object.DestroyImmediate(image);
            }
        }

        static void ObserveCapture(LiveLinkApplier applier, DecalCapture metadata)
        {
            var objects = applier.Objects;
            DecalFrames(applier, "place.bin");
            Assert.AreEqual(3, objects.Count);
            var decal = objects[metadata.overlay];
            var host = objects[metadata.host];
            var wall = objects.Values.FirstOrDefault(obj => obj.name == "Wall");
            RenderDecal(host, "placed");
            if (wall) RenderDecal(wall, "placed-overlay");
            var renderer = decal.GetComponent<MeshRenderer>();
            Assert.AreEqual(2f, renderer.sharedMaterial.GetFloat("_Mode"));
            Assert.IsNull(decal.GetComponent<Collider>());
            var image = renderer.sharedMaterial.mainTexture as Texture2D;
            Assert.NotNull(image);
            var alpha = image.GetPixels32().Select(pixel => pixel.a).ToArray();
            Assert.AreEqual(0, alpha.Min());
            Assert.AreEqual(255, alpha.Max());
            Assert.IsTrue(alpha.Any(a => a > 100 && a < 150));
            var filter = decal.GetComponent<MeshFilter>();
            var before = decal.transform.TransformPoint(filter.sharedMesh.bounds.center);
            var guid = MeshGuid(filter.sharedMesh);
            var hostRenderer = host.GetComponent<MeshRenderer>();
            var map = hostRenderer.sharedMaterial.mainTexture as Texture2D;
            Assert.NotNull(map);
            var pixels = map.GetPixels32();
            DecalFrames(applier, "move.bin");
            Assert.AreEqual(guid, MeshGuid(filter.sharedMesh));
            Assert.AreNotEqual(before, decal.transform.TransformPoint(filter.sharedMesh.bounds.center));
            RenderDecal(host, "moved");
            if (wall) RenderDecal(wall, "moved-overlay");
            var changed = hostRenderer.sharedMaterial.mainTexture as Texture2D;
            Assert.NotNull(changed);
            Assert.IsFalse(pixels.SequenceEqual(changed.GetPixels32()), "UV projection must move");
            DecalFrames(applier, "remove.bin");
            Assert.IsFalse(objects.ContainsKey(metadata.overlay));
            Assert.IsTrue(objects.ContainsKey(metadata.host));
            Assert.AreEqual(2, objects.Count);
            CheckRestored(objects[metadata.host], metadata.restored);
            RenderDecal(host, "removed");
            if (wall) RenderDecal(wall, "removed-overlay");
        }
        [Test]
        public void DecalReplay1640()
        {
            var applier = new LiveLinkApplier();
            if (File.Exists(ProjectFile("capture.json")))
            {
                ObserveCapture(applier, JsonUtility.FromJson<DecalCapture>(File.ReadAllText(ProjectFile("capture.json"))));
                return;
            }
            DecalFrames(applier, "place.bin");
            var objects = applier.Objects;
            InspectDecal(objects[1], true, 16);
            InspectDecal(objects[2], false, 16);
            InspectDecal(objects[3], false, 8);
            var mesh = objects[1].GetComponent<MeshFilter>().sharedMesh;
            var start = mesh.vertices[0];
            var guid = MeshGuid(mesh);
            DecalFrames(applier, "move.bin");
            mesh = objects[1].GetComponent<MeshFilter>().sharedMesh;
            Assert.AreEqual(.25f, Vector3.Distance(start, mesh.vertices[0]), .001f);
            Assert.AreEqual(guid, MeshGuid(mesh));
            InspectDecal(objects[2], false, 16, true);
            InspectDecal(objects[3], false, 8);
            DecalFrames(applier, "remove.bin");
            Assert.IsFalse(objects.ContainsKey(1));
            InspectDecal(objects[2], false, 8);
            InspectDecal(objects[3], false, 8);
            SaveAndReopen();
            applier = new LiveLinkApplier();
            Assert.IsFalse(applier.Objects.ContainsKey(1));
            Assert.AreEqual(6, applier.Objects[2].GetComponent<MeshFilter>().sharedMesh.uv2.Length);
        }
    }
}
