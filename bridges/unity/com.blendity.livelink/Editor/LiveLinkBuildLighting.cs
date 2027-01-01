// SPDX-License-Identifier: GPL-2.0-or-later
using System.Collections.Generic;
using UnityEditor;
using UnityEditor.Build;
using UnityEditor.Build.Reporting;
using UnityEngine;
using UnityEngine.SceneManagement;

namespace Blendity.LiveLink
{
    // Scene bundles reload their own copy without running the editor's delayed
    // restoration. Install native slots before editor-only markers are stripped.
    internal sealed class LiveLinkBuildLighting : IProcessSceneWithReport
    {
        public int callbackOrder => int.MinValue + 100;

        public void OnProcessScene(Scene scene, BuildReport report)
        {
            if (!BuildPipeline.isBuildingPlayer || EditorApplication.isPlayingOrWillChangePlaymode ||
                !scene.IsValid() || !scene.isLoaded || scene != SceneManager.GetActiveScene()) return;
            // The build copy can disappear before the editor restores its scene.
            LiveLinkApplier.QueueAfterBuild(scene.path);
            LiveLinkApplier.InstallBuildLighting(scene);
        }
    }

    public sealed partial class LiveLinkApplier
    {
        internal static void InstallBuildLighting(Scene scene)
        {
            if (scene != SceneManager.GetActiveScene() || Lightmapping.lightingDataAsset ||
                !CanPopulateEmptyAtlas()) return;
            var slots = new Dictionary<Texture2D, int>();
            var pages = new List<LightmapData>();
            var receivers = new List<(MeshRenderer renderer, int slot)>();
            var lights = new HashSet<Light>();
            foreach (var root in scene.GetRootGameObjects())
            {
                foreach (var link in root.GetComponentsInChildren<BlendityLink>(true))
                {
                    if (!BuildReceiver(link, out var renderer)) continue;
                    if (!slots.TryGetValue(link.BakedPage, out int slot))
                    {
                        if (pages.Count >= 65534) return;
                        slot = pages.Count;
                        slots.Add(link.BakedPage, slot);
                        pages.Add(new LightmapData { lightmapColor = link.BakedPage });
                    }
                    receivers.Add((renderer, slot));
                    foreach (var source in link.BakedDirectLights)
                    {
                        lights.Add(source.GetComponent<Light>());
                        lights.UnionWith(PlacementLights(source));
                    }
                }
            }
            if (pages.Count == 0) return;
            LightmapSettings.lightmapsMode = LightmapsMode.NonDirectional;
            LightmapSettings.lightmaps = pages.ToArray();
            foreach (var receiver in receivers) receiver.renderer.lightmapIndex = receiver.slot;
            // Match SetDirectBake without changing editor ownership or writing
            // prefab overrides on temporary build objects.
            foreach (var light in lights)
                light.bakingOutput = new LightBakingOutput {
                    isBaked = true, lightmapBakeType = LightmapBakeType.Mixed,
                    mixedLightingMode = MixedLightingMode.Subtractive,
                    occlusionMaskChannel = -1, probeOcclusionLightIndex = -1
                };
        }

        static bool BuildReceiver(BlendityLink link, out MeshRenderer renderer)
        {
            renderer = null;
            var mesh = link.BakedMesh;
            if (!link.BakedPage || !mesh || !mesh.isReadable || link.BakedTransform != link.transform.localToWorldMatrix ||
                !mesh.HasVertexAttribute(UnityEngine.Rendering.VertexAttribute.TexCoord1)) return false;
            for (int i = 0; i < mesh.subMeshCount; ++i)
                if (mesh.GetTopology(i) != MeshTopology.Triangles) return false;
            var filter = link.GetComponent<MeshFilter>();
            renderer = link.GetComponent<MeshRenderer>();
            if (!filter || filter.sharedMesh != mesh || !renderer ||
                (renderer.lightmapIndex != -1 && renderer.lightmapIndex != 65535) ||
                renderer.lightmapScaleOffset != new Vector4(1, 1, 0, 0) ||
                link.BakedGeometry != GeometrySignature(mesh) || !SupportsSavedDirect(link.BakedDirectLights))
                return false;
            foreach (var source in link.BakedDirectLights)
                if (source.gameObject.scene != link.gameObject.scene) return false;
            return true;
        }
    }
}
