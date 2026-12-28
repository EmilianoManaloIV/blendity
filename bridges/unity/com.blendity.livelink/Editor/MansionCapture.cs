// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using UnityEditor;
using UnityEngine;
using UnityEngine.Playables;
using UnityEngine.Rendering;
using UnityEngine.SceneManagement;

namespace Blendity.LiveLink
{
    public sealed partial class LiveLinkApplier
    {
        MansionTransaction mansion;
        bool mansionUsed;
        string liveSession, liveScene;
        Camera shot, firstCamera;
        Matrix4x4 firstProjection, firstView;
        Action restoreCamera;
        PlayableGraph graph;
        Playable timeline;
        const string ClockName = "_BlendityCaptureSeconds";
        float previousSeconds;
        int frozenTick;
        string firstWall, retainedBake;
        AppliedShot evidence;

        [Serializable]
        sealed class AppliedShot
        {
            public string session, scene, camera, wall, retained, bake, material, state, capture_id;
            public int sequence, wallPage, retainedPage, evaluated_tick, shader_time_us;
            public int materialKey, lights;
            public float westX;
        }

        static void ExpectShot(bool valid, string reason)
        {
            if (!valid) throw new InvalidDataException("Mansion capture: " + reason);
        }

        // Only the explicit batch pilot supplies a fresh, trusted local run directory.
        public void BeginMansionCapture(string absoluteRunDirectory)
        {
            ExpectShot(!mansionUsed && Application.isBatchMode && Bound && LiveLinkClient.Applier == this &&
                LiveLinkClient.Connected && Pipeline == "urp", "requires a new live URP batch session");
            liveSession = Session;
            liveScene = Scene;
            mansion = new MansionTransaction(absoluteRunDirectory, Session,
                () => EditorApplication.timeSinceStartup, ThawMansion);
            mansionUsed = true;
            EditorApplication.update += WatchMansion;
            AssemblyReloadEvents.beforeAssemblyReload += AbortMansionCapture;
        }

        void WatchMansion()
        {
            if (mansion == null) return;
            try { mansion.Check(); }
            catch (Exception e) { AbortMansionCapture(); Debug.LogError(e.Message); }
        }

        public void AbortMansionCapture()
        {
            if (mansion == null) return;
            var run = mansion;
            DetachMansion();
            try { run.Abort(); }
            catch (Exception e) { Debug.LogException(e); }
        }

        void DetachMansion()
        {
            EditorApplication.update -= WatchMansion;
            AssemblyReloadEvents.beforeAssemblyReload -= AbortMansionCapture;
            mansion = null;
        }

        public bool AdvanceMansionCapture()
        {
            try
            {
                ExpectShot(mansion != null && Bound && Session == liveSession && Scene == liveScene &&
                    LiveLinkClient.Applier == this && LiveLinkClient.Connected, "lost live session");
                if (!mansion.Advance(LiveLinkClient.Messages, SettledMansion, FreezeMansion, ObserveMansion, SaveMansion))
                    return false;
                DetachMansion();
                return true;
            }
            catch { AbortMansionCapture(); throw; }
        }

        bool SettledMansion(int tick)
        {
            ExpectShot(LiveLinkClient.MansionDrained(this) && !receiver.HasPendingTransfer && bindings.Count == 0 && seen == null &&
                Counts.TryGetValue("sync_end", out int syncs) && syncs == 1 && Report == "", "incomplete application");
            return meshStale.Count == 0 && colliderStale.Count == 0 && !EditorApplication.isUpdating &&
                !ShaderUtil.anythingCompiling && !Lightmapping.isRunning;
        }

        // The display module is independently deployable. Missing diagnostics must fail closed.
        static void DisplayModule(string name, params object[] args)
        {
            var method = typeof(RenderProfiles).GetMethod(name);
            if (method == null) throw new NotSupportedException("Missing frozen URP display module: " + name);
            method.Invoke(null, args);
        }

        void FreezeMansion(int tick)
        {
            previousSeconds = Shader.GetGlobalFloat(ClockName);
            frozenTick = tick;
            shot = Objects[12].GetComponent<Camera>();
            ExpectShot(Counts.TryGetValue("camera", out int cameras) && cameras > 0 &&
                shot && !shot.enabled && !shot.targetTexture && !shot.stereoEnabled &&
                shot.name == "Gallery_mansion_" + tick + "_Mono", "camera identity");
            var camera = shot;
            var oldColor = camera.backgroundColor;
            bool hdr = camera.allowHDR, msaa = camera.allowMSAA, dynamicScale = camera.allowDynamicResolution;
            float aspect = camera.aspect;
            var type = FindType("UnityEngine.Rendering.Universal.UniversalAdditionalCameraData");
            var data = camera.GetComponent(type);
            bool added = !data;
            if (added) data = camera.gameObject.AddComponent(type);
            restoreCamera = () =>
            {
                if (added && data) UnityEngine.Object.DestroyImmediate(data);
                if (!camera) return;
                camera.backgroundColor = oldColor;
                camera.allowHDR = hdr;
                camera.allowMSAA = msaa;
                camera.allowDynamicResolution = dynamicScale;
                camera.aspect = aspect;
            };
            camera.backgroundColor = new Color(oldColor.r, oldColor.g, oldColor.b, 1);
            camera.allowHDR = true;
            camera.allowMSAA = camera.allowDynamicResolution = false;
            camera.aspect = 1920f / 1080;
            ExpectShot(!(bool)type.GetProperty("renderPostProcessing").GetValue(data) &&
                type.GetProperty("antialiasing").GetValue(data).ToString() == "None", "post or AA active");

            // Static Edit Mode only. The manual graph owns the evaluation clock. No
            // attempt to relabel Time.frameCount or replace URP's built-in _Time.
            graph = PlayableGraph.Create("Blendity Mansion");
            graph.SetTimeUpdateMode(DirectorUpdateMode.Manual);
            timeline = Playable.Create(graph);
            timeline.SetTime(tick / 60.0);
            graph.Evaluate(0);
            Shader.SetGlobalFloat(ClockName, (float)timeline.GetTime());
            CheckStaticScene();
            DisplayModule("CalibrateFrozen", camera);
            ExpectShot(!ShaderUtil.anythingCompiling, "shaders compiling after calibration");
            if (tick == 0)
            {
                firstCamera = shot;
                firstProjection = shot.projectionMatrix;
                firstView = shot.worldToCameraMatrix;
            }
        }

        void ThawMansion()
        {
            try
            {
                Shader.SetGlobalFloat(ClockName, previousSeconds);
                if (graph.IsValid()) graph.Destroy();
            }
            finally
            {
                var restore = restoreCamera;
                restoreCamera = null;
                shot = null;
                restore?.Invoke();
            }
        }

        (int tick, int micros) ReadClock()
        {
            double seconds = timeline.GetTime();
            float shader = Shader.GetGlobalFloat(ClockName);
            ExpectShot(seconds == frozenTick / 60.0 && shader == (float)seconds, "clock drift");
            return ((int)Math.Round(seconds * 60), (int)Math.Round(shader * 1000000.0));
        }

        void CheckStaticScene()
        {
            var scene = SceneManager.GetActiveScene();
            ExpectShot(!Playing && !EditorApplication.isPlayingOrWillChangePlaymode && !AnimationMode.InAnimationMode() &&
                Clips.Count == 0 && scene == root.gameObject.scene && SceneManager.sceneCount == 1 &&
                scene.rootCount == 1 && Objects.Count == 4 && root.GetComponentsInChildren<Renderer>(true).Length == 2 &&
                root.GetComponentsInChildren<Camera>(true).Length == 1 && root.GetComponentsInChildren<Light>(true).Length == 1 &&
                exposureStops == 0 && gradeStops == 0 && viewTransform == "Standard" && effects.Count == 0 &&
                !RenderSettings.skybox && !RenderSettings.fog && CurrentPipeline() == "urp", "unsupported scene or look");
            foreach (var component in root.GetComponentsInChildren<Component>(true))
            {
                ExpectShot(component, "missing component");
                if (component is Transform || component is MeshRenderer || component is MeshFilter ||
                    component is Collider || component is Light || component is Camera || component is BlendityLink ||
                    component is BlendityPart || component is BlendityLook || component is VolumeAdapters ||
                    component is BlendityVolumeGroup || component is BlendityVolumeRelay) continue;
                string type = component.GetType().FullName;
                ExpectShot(type == "UnityEngine.Rendering.Volume" ||
                    type == "UnityEngine.Rendering.Universal.UniversalAdditionalCameraData" ||
                    type == "UnityEngine.Rendering.Universal.UniversalAdditionalLightData", "unbound component " + type);
            }
        }

        static string ShotIdentity(UnityEngine.Object item)
        {
#if UNITY_6000_5_OR_NEWER
            return item.GetEntityId().ToString();
#else
            return item.GetInstanceID().ToString();
#endif
        }

        static string Fingerprint(string value)
        {
            using (var sha = SHA256.Create())
                return BitConverter.ToString(sha.ComputeHash(Encoding.UTF8.GetBytes(value))).Replace("-", "").ToLowerInvariant();
        }

        string ObserveOwner(long id, bool baked, StringBuilder state)
        {
            var go = Objects[id];
            var link = go.GetComponent<BlendityLink>();
            var renderer = go.GetComponent<MeshRenderer>();
            var mesh = go.GetComponent<MeshFilter>().sharedMesh;
            ExpectShot(link.Id == id && go.activeInHierarchy && renderer.enabled && !renderer.forceRenderingOff &&
                !renderer.HasPropertyBlock() && mesh && mesh.isReadable && mesh == appliedMeshes[id] &&
                mesh.vertexCount > 0 && mesh.subMeshCount == 1 && mesh.GetIndexCount(0) > 0 &&
                (shot.cullingMask & (1 << go.layer)) != 0, "mesh " + id);
            if (id == 10)
            {
                // UV2 disappears with the stale page. That alone cannot prove the wall moved.
                evidence.westX = mesh.vertices.Min(position => position.x);
                ExpectShot(evidence.westX == (frozenTick == 0 ? -.25f : -.5f), "west wall position");
            }
            string geometry = GeometrySignature(mesh);
            state.Append(geometry).Append(EditorJsonUtility.ToJson(mesh));
            var material = renderer.sharedMaterial;
            ExpectShot(material && material.shader && material.shader.isSupported &&
                material.shader.name == "Universal Render Pipeline/Lit" &&
                AssetDatabase.GetAssetPath(material.shader) == "Packages/com.unity.render-pipelines.universal/Shaders/Lit.shader" &&
                renderer.sharedMaterials.Length == 1 &&
                importedSlots[renderer].SequenceEqual(renderer.sharedMaterials) && materialRevisions.ContainsKey((id, 1)) &&
                materialStamps.TryGetValue(material, out int stamp) && stamp == EditorUtility.GetDirtyCount(material) &&
                AppliedMaterial(id, 1) && slots[id].SequenceEqual(new[] { 1 }), "material " + id);
            foreach (string property in material.GetTexturePropertyNames())
                ExpectShot(!material.GetTexture(property), "unexpected texture " + property);
            evidence.materialKey = slots[id][0];
            evidence.material = Fingerprint(EditorJsonUtility.ToJson(material));
            state.Append(evidence.material);
            int index = renderer.lightmapIndex;
            if (id == 10) evidence.wallPage = index;
            else evidence.retainedPage = index;
            if (!baked)
            {
                ExpectShot(!link.BakedPage && !link.BakedMesh && (index == -1 || index == 65535), "stale wall bake");
                return geometry;
            }
            var maps = LightmapSettings.lightmaps;
            ExpectShot(link.BakedDirectLights != null && link.BakedDirectLights.Length == 0 &&
                link.BakedMesh == mesh && link.BakedTransform == go.transform.localToWorldMatrix &&
                link.BakedGeometry == geometry && mesh.uv2.Length == mesh.vertexCount && link.BakedPage &&
                (uint)index < maps.Length && maps[index].lightmapColor == link.BakedPage &&
                !maps[index].lightmapDir && !maps[index].shadowMask &&
                renderer.lightmapScaleOffset == new Vector4(1, 1, 0, 0), "page " + id);
            var page = link.BakedPage;
            ExpectShot(page.isReadable && pages.ContainsValue(page) && page.filterMode == FilterMode.Bilinear &&
                page.wrapMode == TextureWrapMode.Clamp && LightmapSettings.lightmapsMode == LightmapsMode.NonDirectional,
                "untracked page");
            using (var hash = SHA256.Create())
                evidence.bake = ShotIdentity(page) + "/" + Convert.ToBase64String(hash.ComputeHash(page.GetRawTextureData()))
                    + "/" + page.updateCount;
            state.Append(evidence.bake);
            return geometry;
        }

        string ObserveMansion()
        {
            ExpectShot(mansion != null && Bound && Session == liveSession && Scene == liveScene &&
                SettledMansion(frozenTick) && shot && shot == Objects[12].GetComponent<Camera>() &&
                shot.gameObject.activeInHierarchy && !shot.enabled && !shot.targetTexture &&
                shot.name == "Gallery_mansion_" + frozenTick + "_Mono", "application changed");
            ExpectShot(shot == firstCamera && shot.projectionMatrix.Equals(firstProjection) &&
                shot.worldToCameraMatrix.Equals(firstView) && !shot.orthographic && !shot.usePhysicalProperties &&
                shot.transform.position == new Vector3(2, 2.3f, 3.8f) && Mathf.Approximately(shot.fieldOfView, 60) &&
                Mathf.Approximately(shot.nearClipPlane, .1f) && Mathf.Approximately(shot.farClipPlane, 1000),
                "camera changed between shots");
            CheckStaticScene();
            var clock = ReadClock();
            var light = Objects[999991].GetComponent<Light>();
            ExpectShot(light.GetComponent<BlendityLink>().Id == 999991 &&
                shot.GetComponent<BlendityLink>().Id == 12 && light.isActiveAndEnabled && light.type == LightType.Point && light.intensity > 0 &&
                !light.cookie && lightRevisions.ContainsKey(999991) && StillLinked(999991, light) &&
                light.lightmapBakeType == LightmapBakeType.Mixed && !light.bakingOutput.isBaked &&
                (light.cullingMask & (1 << Objects[10].layer)) != 0 && (light.cullingMask & (1 << Objects[11].layer)) != 0 &&
                light.transform.position == new Vector3(2, 3, 2) && environmentRevision != 0 &&
                linkedAmbient.HasValue && linkedAmbient.Value.Matches(AmbientState.Read()), "applied lighting");
            evidence = new AppliedShot { session = Session, scene = Scene, camera = shot.name,
                sequence = LiveLinkClient.Messages, evaluated_tick = clock.tick, shader_time_us = clock.micros, lights = 1 };
            var state = new StringBuilder();
            var ambient = AmbientState.Read();
            var baking = light.bakingOutput;
            state.Append(baking.isBaked).Append(baking.lightmapBakeType).Append(baking.mixedLightingMode)
                .Append(baking.occlusionMaskChannel).Append(baking.probeOcclusionLightIndex)
                .Append(ambient.Mode).Append(ambient.Sky.ToString("R")).Append(ambient.Equator.ToString("R"))
                .Append(ambient.Ground.ToString("R")).Append(ambient.Strength.ToString("R"))
                .Append(ambient.Reflection.ToString("R")).Append(QualitySettings.GetQualityLevel())
                .Append(ShotIdentity(GraphicsSettings.currentRenderPipeline));
            evidence.wall = ObserveOwner(10, frozenTick == 0, state);
            evidence.retained = ObserveOwner(11, true, state);
            if (frozenTick == 0 && firstWall == null)
            {
                firstWall = evidence.wall;
                retainedBake = evidence.retained + evidence.bake;
            }
            ExpectShot((frozenTick == 0) == (firstWall == evidence.wall) &&
                retainedBake == evidence.retained + evidence.bake, "wall edit or retained bake");
            foreach (var item in root.GetComponentsInChildren<Component>(true))
                state.Append(ShotIdentity(item)).Append(item.gameObject.layer).Append(item.gameObject.activeSelf)
                    .Append(EditorJsonUtility.ToJson(item));
            state.Append(EditorJsonUtility.ToJson(GraphicsSettings.currentRenderPipeline))
                .Append(shot.projectionMatrix.ToString("R")).Append(shot.worldToCameraMatrix.ToString("R"))
                .Append(JsonUtility.ToJson(evidence));
            return evidence.state = ObserveMaterials(Fingerprint(state.ToString()));
        }

        (int tick, int micros) SaveMansion(string folder, string id)
        {
            int count = 0;
            (int tick, int micros) observed = (-1, -1);
            void AtRender(ScriptableRenderContext context, Camera camera)
            {
                if (camera != shot) return;
                ++count;
                observed = ReadClock();
                CheckRenderMaterials();
            }
            string png = Path.Combine(folder, "receiver.png");
            RenderPipelineManager.beginCameraRendering += AtRender;
            try { DisplayModule("CaptureFrozen", shot, png, id); }
            finally { RenderPipelineManager.beginCameraRendering -= AtRender; }
            var meta = (Dictionary<string, object>)MiniJson.Parse(File.ReadAllText(Path.ChangeExtension(png, "linear.json")), true);
            var controls = meta.GetDict("controls");
            var linear = meta.GetDict("linear");
            ExpectShot(count == 1 && observed.tick == frozenTick && meta.GetNumber("schema") == 2 &&
                meta.GetString("capture_id") == id && meta.GetString("sha256") == MansionTransaction.Hash(Path.ChangeExtension(png, "linear.rgb")) &&
                meta.GetString("displaySha256") == MansionTransaction.Hash(png) &&
                meta.GetString("displayMetadataSha256") == MansionTransaction.Hash(png + ".json") &&
                linear.GetNumber("msaa") == 1 && linear.GetString("antialiasing") == "None" &&
                linear.GetDict("camera").GetString("camera") == shot.name &&
                controls.GetNumber("exposure_ev", -1) == 0 && controls.GetString("view") == "Standard-sRGB",
                "unverified render or output");
            SaveMaterials(folder);
            evidence.capture_id = id;
            using (var stream = new FileStream(Path.Combine(folder, "receiver-state.json"), FileMode.CreateNew))
            using (var writer = new StreamWriter(stream)) writer.Write(JsonUtility.ToJson(evidence));
            return observed;
        }
    }
}
