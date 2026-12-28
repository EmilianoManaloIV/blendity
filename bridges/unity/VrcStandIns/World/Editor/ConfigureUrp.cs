// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.IO;
using UnityEditor;
using UnityEngine;
using UnityEngine.Rendering;
using UnityEngine.Rendering.Universal;

namespace Blendity.Replay
{
    // Copied only into the runner's disposable world project.
    public static class ConfigureUrp
    {
        public static void Run()
        {
            if (!File.Exists(Path.Combine(Application.dataPath, "..", ".blendity-smoke-project")))
                throw new InvalidOperationException("Expected a marked replay project.");

            const string path = "Assets/BlendityReplayPipeline.asset";
            var asset = AssetDatabase.LoadAssetAtPath<UniversalRenderPipelineAsset>(path);
            if (!asset)
            {
                var renderer = ScriptableObject.CreateInstance<UniversalRendererData>();
                asset = UniversalRenderPipelineAsset.Create(renderer);
                AssetDatabase.CreateAsset(asset, path);
                AssetDatabase.AddObjectToAsset(renderer, asset);
                EditorUtility.SetDirty(asset);
            }
            GraphicsSettings.defaultRenderPipeline = asset;
            AssetDatabase.SaveAssets();
            if (!EditorUtility.IsPersistent(asset) || GraphicsSettings.currentRenderPipeline != asset)
                throw new InvalidOperationException("URP is inactive in the world replay.");
            Debug.Log("Blendity world replay selected " + asset.GetType().Name);
        }
    }
}
