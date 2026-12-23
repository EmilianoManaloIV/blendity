// SPDX-License-Identifier: GPL-2.0-or-later
// Copy to Assets (outside Editor) only in the disposable AtlasSmoke1095 project.
// Build the saved Assets/Atlas1095.unity as the first scene. Read the player log.
using Blendity.LiveLink;
using UnityEngine;
using UnityEngine.SceneManagement;

public static class AtlasPlayer1095
{
    [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.AfterSceneLoad)]
    static void Inspect()
    {
        var scene = SceneManager.GetActiveScene();
        if (scene.name != "Atlas1095") return;
        BlendityLink mesh = null;
        Light sun = null;
        foreach (var root in scene.GetRootGameObjects())
            foreach (var link in root.GetComponentsInChildren<BlendityLink>(true))
            {
                if (link.Id == 7) mesh = link;
                if (link.Id == 8) sun = link.GetComponent<Light>();
            }
        var renderer = mesh ? mesh.GetComponent<MeshRenderer>() : null;
        var maps = LightmapSettings.lightmaps;
        bool assets = mesh && mesh.BakedPage && mesh.BakedMesh &&
            mesh.BakedMesh.HasVertexAttribute(UnityEngine.Rendering.VertexAttribute.TexCoord1) &&
            mesh.BakedPage.format == TextureFormat.RGBAFloat;
        bool assigned = assets && renderer && (uint)renderer.lightmapIndex < maps.Length &&
            maps[renderer.lightmapIndex]?.lightmapColor == mesh.BakedPage;
        bool mixed = sun && sun.enabled && sun.bakingOutput.isBaked &&
            sun.bakingOutput.lightmapBakeType == LightmapBakeType.Mixed &&
            sun.bakingOutput.mixedLightingMode == MixedLightingMode.Subtractive;
        string report = $"1095 player assets={assets} assigned={assigned} mixed={mixed}";
        if (assets && assigned && mixed) Debug.Log(report);
        else Debug.LogError(report);
    }
}
