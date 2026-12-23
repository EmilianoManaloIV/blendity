// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.Collections.Generic;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;

namespace Blendity.LiveLink
{
    public static class NativeBake
    {
        const string Menu = "Tools/Blendity/Bake Lighting in Scene Copy";
        internal const string Remedy = " Keep lights live or choose " + Menu + ".";
        static Scene copy;
        static string path;
        static bool completed, cancelled;
        static readonly List<MeshRenderer> targets = new List<MeshRenderer>();

        // BAP1 direction needs a verified world basis and decode convention. Mask needs
        // matching Unity occlusion channels and Mixed lights. Never drop either silently.
        public static string ImportIssue(string pipeline, bool direct, bool direction, bool mask)
        {
            if (direction && mask) return "Directional lighting and shadow masks are unverified." + Remedy;
            if (direction) return "Directional lighting is unverified." + Remedy;
            if (mask) return "Shadow mask channel assignments are unverified." + Remedy;
            if (pipeline == "" || pipeline == "builtin" || pipeline == "urp" ||
                pipeline == "UniversalRenderPipelineAsset") return null;
            return (direct ? "Mixed Subtractive direct lighting" : "Color page decoding") +
                " is unsupported in " + pipeline + "." + Remedy;
        }

        static IEnumerable<MeshRenderer> Eligible(Scene scene)
        {
            foreach (var root in scene.GetRootGameObjects())
                foreach (var link in root.GetComponentsInChildren<BlendityLink>())
                {
                    var renderer = link.GetComponent<MeshRenderer>();
                    var filter = link.GetComponent<MeshFilter>();
                    if (link.Kind == "mesh" && renderer && renderer.enabled && link.gameObject.activeInHierarchy &&
                        filter && filter.sharedMesh && EditorUtility.IsPersistent(filter.sharedMesh) &&
                        filter.sharedMesh.isReadable && GameObjectUtility.AreStaticEditorFlagsSet(link.gameObject, StaticEditorFlags.ContributeGI))
                        yield return renderer;
                }
        }

        // A refused supplemental GLB can leave the original mesh without UV2.
        // Freeze the copy so a later sync cannot mutate its baked triangles.
        internal static Mesh StageMesh(Mesh source, string assetPath)
        {
            var mesh = UnityEngine.Object.Instantiate(source);
            try
            {
                if (!mesh.HasVertexAttribute(UnityEngine.Rendering.VertexAttribute.TexCoord1) &&
                    !Unwrapping.GenerateSecondaryUVSet(mesh))
                    throw new InvalidOperationException("Unity could not unwrap " + source.name);
                if (System.IO.File.Exists(assetPath) || AssetDatabase.GenerateUniqueAssetPath(assetPath) != assetPath)
                    throw new InvalidOperationException("Occupied bake mesh path " + assetPath);
                AssetDatabase.CreateAsset(mesh, assetPath);
                if (!EditorUtility.IsPersistent(mesh)) throw new InvalidOperationException("Cannot save " + assetPath);
                return mesh;
            }
            finally
            {
                if (!EditorUtility.IsPersistent(mesh)) UnityEngine.Object.DestroyImmediate(mesh);
            }
        }

        internal const string ImportMenu = "Tools/Blendity/Use Blendity Lighting in Scene Copy";

        [MenuItem(ImportMenu)]
        static void UseBlendityLighting()
        {
            if (!CanPrepareCopy())
            {
                Debug.LogWarning("Disconnect Live Link, save one open scene under Assets and finish other bakes first.");
                return;
            }
            if (!EditorUtility.DisplayDialog("Use Blendity lighting in a new scene?",
                "Open a separate copy with Unity's baked lighting detached. The copy will use Blendity color lightmaps. " +
                "Linked lights will follow Blendity again. Other objects in the copy lose Unity baked lighting. The source scene and its lighting files are preserved. " +
                "After copying, connect Live Link and save the copy once the maps arrive.",
                "Prepare copy", "Cancel")) return;
            try
            {
                var result = CreateBlendityCopy();
                Debug.Log("Ready for Blendity lightmaps in " + result.path +
                    ". Connect Live Link to receive the scene, then save this copy.");
            }
            catch (Exception e) { Debug.LogException(e); }
        }

        static bool CanPrepareCopy()
        {
            var source = SceneManager.GetActiveScene();
            return LiveLinkApplier.CompatiblePipeline(false) && path == null && !Lightmapping.isRunning && !EditorApplication.isPlayingOrWillChangePlaymode &&
                !LiveLinkClient.Busy && SceneManager.sceneCount == 1 && source.IsValid() && source.isLoaded &&
                !source.isDirty && source.path.StartsWith("Assets/", StringComparison.Ordinal) &&
                source.path.EndsWith(".unity", StringComparison.OrdinalIgnoreCase) &&
                UnityEditor.SceneManagement.PrefabStageUtility.GetCurrentPrefabStage() == null;
        }

        internal static Scene CreateBlendityCopy()
        {
            if (!CanPrepareCopy()) throw new InvalidOperationException("Use a saved, disconnected scene.");
            var source = SceneManager.GetActiveScene();
            string destination = AssetDatabase.GenerateUniqueAssetPath(
                source.path.Substring(0, source.path.Length - 6) + " - Blendity Lighting.unity");
            if (string.IsNullOrEmpty(destination) || destination == source.path ||
                !AssetDatabase.CopyAsset(source.path, destination))
                throw new InvalidOperationException("Cannot create the lighting copy.");
            LiveLinkClient.Hold();
            var scene = EditorSceneManager.OpenScene(destination, OpenSceneMode.Single);
            if (!scene.isLoaded || scene.path != destination || SceneManager.GetActiveScene() != scene ||
                SceneManager.sceneCount != 1 || Lightmapping.isRunning)
                throw new InvalidOperationException("The lighting copy must be the only active scene.");
            LiveLinkApplier.PrepareBlendityLighting(scene);
            EditorSceneManager.MarkSceneDirty(scene);
            if (!EditorSceneManager.SaveScene(scene))
                throw new InvalidOperationException("Could not save the lighting copy.");
            return scene;
        }

        [MenuItem(Menu)]
        static void StartCopy()
        {
            var source = SceneManager.GetActiveScene();
            if (path != null || Lightmapping.isRunning || EditorApplication.isPlayingOrWillChangePlaymode ||
                SceneManager.sceneCount != 1 || source.isDirty || !source.path.StartsWith("Assets/", StringComparison.Ordinal) ||
                LiveLinkClient.Busy)
            {
                Debug.LogWarning("Disconnect Live Link, save one open scene under Assets and finish other bakes first.");
                return;
            }
            int count = 0;
            long vertices = 0;
            foreach (var renderer in Eligible(source))
            {
                count++;
                vertices += renderer.GetComponent<MeshFilter>().sharedMesh.vertexCount;
            }
            if (count == 0)
            {
                Debug.LogWarning("A native bake needs active, readable linked mesh assets marked Contribute GI.");
                return;
            }
            if (!EditorUtility.DisplayDialog("Bake a scene copy?",
                $"Duplicate {count} linked static meshes ({vertices:N0} vertices), generate missing UV2 and replace lighting in a new copy. " +
                "Unity bakes the whole scene. This may take minutes or longer. Materials remain shared. " +
                "Pause auto-connect until Connect and leave the copy open until finished.", "Bake copy", "Cancel")) return;

            string folder = AssetDatabase.GUIDToAssetPath(AssetDatabase.CreateFolder("Assets", "BlendityBake-" + Guid.NewGuid().ToString("N")));
            if (string.IsNullOrEmpty(folder)) return;
            string destination = folder + "/Lighting.unity";
            if (!AssetDatabase.CopyAsset(source.path, destination))
            {
                Debug.LogError("Could not create " + destination);
                return;
            }
            try
            {
                LiveLinkClient.Hold();
                copy = EditorSceneManager.OpenScene(destination, OpenSceneMode.Single);
                if (copy.path != destination || source.isLoaded || SceneManager.sceneCount != 1)
                    throw new InvalidOperationException("Could not isolate the bake copy.");
                LiveLinkApplier.DetachForNativeBake(copy);
                Lightmapping.lightingDataAsset = null;
                targets.AddRange(Eligible(copy));
                if (targets.Count != count) throw new InvalidOperationException("Bake targets changed during copy.");
                for (int i = 0; i < targets.Count; i++)
                {
                    if (EditorUtility.DisplayCancelableProgressBar("Preparing static meshes", destination, (float)i / targets.Count))
                    {
                        Finish(false);
                        return;
                    }
                    var renderer = targets[i];
                    var filter = renderer.GetComponent<MeshFilter>();
                    filter.sharedMesh = StageMesh(filter.sharedMesh, folder + "/Mesh-" + i + ".asset");
                    PrefabUtility.RecordPrefabInstancePropertyModifications(filter);
                    renderer.receiveGI = ReceiveGI.Lightmaps;
                    PrefabUtility.RecordPrefabInstancePropertyModifications(renderer);
                }
                EditorSceneManager.MarkSceneDirty(copy);
                path = destination;
                completed = cancelled = false;
                Lightmapping.bakeCompleted += Complete;
                EditorApplication.update += Monitor;
                AssemblyReloadEvents.beforeAssemblyReload += Interrupt;
                if (!Lightmapping.BakeAsync()) throw new InvalidOperationException("Unity refused the bake. Check baked GI settings.");
            }
            catch (Exception e)
            {
                Finish(false);
                Debug.LogException(e);
            }
        }

        static void Complete() => completed = true;

        static bool Current() => copy.isLoaded && copy.path == path && SceneManager.sceneCount == 1 &&
            SceneManager.GetActiveScene() == copy && !LiveLinkClient.Busy && LiveLinkClient.Held &&
            !EditorApplication.isPlayingOrWillChangePlaymode;

        static void Interrupt()
        {
            if (Lightmapping.isRunning) Lightmapping.Cancel();
            Finish(false);
        }

        static bool ValidOutput()
        {
            string folder = path.Substring(0, path.Length - ".unity".Length) + "/";
            if (!AssetDatabase.GetAssetPath(Lightmapping.lightingDataAsset).StartsWith(folder, StringComparison.Ordinal))
                return false;
            var maps = LightmapSettings.lightmaps;
            foreach (var renderer in targets)
            {
                if (!renderer || renderer.gameObject.scene != copy || (uint)renderer.lightmapIndex >= maps.Length)
                    return false;
                var map = maps[renderer.lightmapIndex];
                if (map == null || !map.lightmapColor ||
                    !AssetDatabase.GetAssetPath(map.lightmapColor).StartsWith(folder, StringComparison.Ordinal) ||
                    (LightmapSettings.lightmapsMode == LightmapsMode.CombinedDirectional && !map.lightmapDir))
                    return false;
            }
            return targets.Count > 0;
        }

        static void Monitor()
        {
            try
            {
                if (!Current()) cancelled = true;
                if (Lightmapping.isRunning)
                {
                    if (!cancelled)
                        cancelled = EditorUtility.DisplayCancelableProgressBar("Unity lighting", path, Lightmapping.buildProgress);
                    if (cancelled) Lightmapping.Cancel();
                    return;
                }
                bool valid = !cancelled && completed && ValidOutput();
                EditorUtility.ClearProgressBar();
                Finish(valid && EditorUtility.DisplayDialog("Save baked copy?", path +
                    "\nAll selected renderers have native maps. Save the current scene including any edits?",
                    "Save copy", "Leave unsaved") && Current() && EditorSceneManager.SaveScene(copy));
            }
            catch (Exception e)
            {
                Interrupt();
                Debug.LogException(e);
            }
        }

        static void Finish(bool saved)
        {
            Lightmapping.bakeCompleted -= Complete;
            EditorApplication.update -= Monitor;
            AssemblyReloadEvents.beforeAssemblyReload -= Interrupt;
            EditorUtility.ClearProgressBar();
            if (saved) Debug.Log("Saved native lighting in " + path);
            else Debug.LogWarning("Bake cancelled, incomplete or unsaved. Inspect the copy before using it. " +
                "Reopen the original to resume Live Link.");
            targets.Clear();
            path = null;
        }
    }
}
