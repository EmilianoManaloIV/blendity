// SPDX-License-Identifier: GPL-2.0-or-later
// Round 397 (task 0374): VRC Light Volumes (red.sim.lightvolumes 3, MIT) through Live Link. With the package in the
// project, a Blendity Light Volume becomes its LightVolumeInstance (the box is the object's transform, as the package's
// is) and a light with Light Volume on gets a PointLightVolumeInstance beside Unity's own; then the package's own scene
// setup registers them with the scene's Light Volume Manager, making one when there is none. The package's types and
// editor routines are reached by name and reflection, as VRChat's SDK is, so the bridge compiles - and makes nothing of
// the package's - without it. In a world project the package's components are UdonSharp behaviours: they are added
// through UdonSharp's own Undo helper and their fields copied to Udon, as the package does.
using System;
using System.Collections.Generic;
using System.Linq;
using System.Reflection;
using UnityEditor.SceneManagement;
using UnityEditor;
using UnityEngine;
using UnityEngine.Rendering;

namespace Blendity.LiveLink
{
    public sealed partial class LiveLinkApplier
    {
        const int MaxImportedProbes = 8192;
        LightProbes originalProbes, previewProbes;
        static LiveLinkApplier previewOwner;
        Vector3[] pendingPositions;
        SphericalHarmonicsL2[] pendingSH;
        long pendingOwner, activeProbeOwner;
        SphericalHarmonicsL2[] previewValues;
        readonly Dictionary<long, ulong> probeRevisions = new Dictionary<long, ulong>();
        readonly Dictionary<long, Bounds> probeBounds = new Dictionary<long, Bounds>();
        public bool TryGetProbeBounds(long id, out Bounds bounds) { return probeBounds.TryGetValue(id, out bounds); }
        public Bounds ImportedProbeBounds { get; private set; }

        void ForgetProbe(long id)
        {
            probeRevisions.Remove(id);
            probeBounds.Remove(id);
            if (activeProbeOwner == id) EndProbePreview();
            if (pendingOwner != id) return;
            pendingOwner = 0;
            ImportedProbeBounds = default;
            pendingPositions = null;
            pendingSH = null;
        }

        // ProbeSH::basis (ADR 0116) includes the normalization constants. Unity stores
        // polynomial weights. 1079 already uses Unity world axes. No glTF mirror or second convolution.
        static readonly float[] SHFactors = {
            0.282095f, 0.488603f, 0.488603f, 0.488603f, 1.092548f,
            1.092548f, 0.315392f, 1.092548f, 0.546274f
        };

        static void DecodeSH(Dictionary<string, object> body, out Vector3[] positions, out SphericalHarmonicsL2[] sh)
        {
            positions = null;
            sh = null;
            if (!body.ContainsKey("capture")) throw new FormatException("capture");
            if (body.Get("capture") == null) return;
            var capture = body.GetDict("capture");
            if (capture == null || capture.GetString("source") != "blendity" ||
                capture.GetString("revision") != body.GetString("revision") || capture.GetString("format") != "sh9_rgb")
                throw new FormatException("SH provenance");
            int count = Photometry.Code(capture, "count", MaxImportedProbes);
            var data = capture.GetList("data");
            if (count == 0 || data.Count != count * 30) throw new FormatException("SH length");
            positions = new Vector3[count];
            sh = new SphericalHarmonicsL2[count];
            int cursor = 0;
            for (int i = 0; i < count; i++)
            {
                positions[i] = new Vector3(Photometry.Element(data, cursor++),
                    Photometry.Element(data, cursor++), Photometry.Element(data, cursor++));
                for (int k = 0; k < 9; k++)
                    for (int channel = 0; channel < 3; channel++)
                    {
                        float value = SHFactors[k] * Photometry.Element(data, cursor++);
                        if (float.IsInfinity(value)) throw new FormatException("SH overflow");
                        sh[i][channel, k] = value;
                    }
            }
        }

        // The scene stores exact component and texture references. Avoid editor instance IDs
        // and transient render targets in the settings fingerprint across scene reloads.
        [Serializable]
        struct ReflectionSettings
        {
            public bool enabled, projection, hdr, dynamicObjects;
            public Vector3 center, size;
            public Color background;
            public float intensity, blend, near, far, shadowDistance;
            public int mode, refresh, slicing, clearFlags, importance, resolution, mask;

            public ReflectionSettings(ReflectionProbe probe)
            {
                enabled = probe.enabled;
                projection = probe.boxProjection;
                hdr = probe.hdr;
                dynamicObjects = probe.renderDynamicObjects;
                center = probe.center;
                size = probe.size;
                background = probe.backgroundColor;
                intensity = probe.intensity;
                blend = probe.blendDistance;
                near = probe.nearClipPlane;
                far = probe.farClipPlane;
                shadowDistance = probe.shadowDistance;
                mode = (int)probe.mode;
                refresh = (int)probe.refreshMode;
                slicing = (int)probe.timeSlicingMode;
                clearFlags = (int)probe.clearFlags;
                importance = probe.importance;
                resolution = probe.resolution;
                mask = probe.cullingMask;
            }
        }

        // Preserve the original signature for Unity captures and older scenes.
        // Only an explicit source receipt can authorize replacing a delivered cube.
        static bool ReceivedReflection(BlendityLink link) =>
            link.LinkedReflectionStamp?.StartsWith("cube1:", StringComparison.Ordinal) == true;

        static string ReflectionStamp(BlendityLink link, ReflectionProbe probe, bool received)
        {
            string settings = LightStamp(link.Id, JsonUtility.ToJson(new ReflectionSettings(probe)));
            if (!received) return settings;
            var cube = probe.customBakedTexture as Cubemap;
            if (!cube || !cube.isReadable || cube.width > 128 || cube.format != TextureFormat.RGBAFloat)
                return null;
            string path = AssetDatabase.GetAssetPath(cube);
            if (!path.StartsWith(ReflectionFolder, StringComparison.Ordinal) ||
                AssetDatabase.LoadMainAssetAtPath(path) != cube) return null;
            // A reference alone misses in-place edits, including unsaved mip edits.
            using var bytes = new System.IO.MemoryStream();
            using var writer = new System.IO.BinaryWriter(bytes);
            for (int mip = 0; mip < cube.mipmapCount; ++mip)
                for (int face = 0; face < 6; ++face)
                    foreach (var c in cube.GetPixels((CubemapFace)face, mip))
                    {
                        writer.Write(c.r);
                        writer.Write(c.g);
                        writer.Write(c.b);
                        writer.Write(c.a);
                    }
            using var hash = System.Security.Cryptography.SHA256.Create();
            string pixels = Convert.ToBase64String(hash.ComputeHash(bytes.GetBuffer(), 0, (int)bytes.Length));
            return "cube1:" + LightStamp(link.Id, settings + ":" + link.ProjectScope + ":" +
                AssetDatabase.AssetPathToGUID(path) + ":" + cube.name + ":" + cube.width + ":" +
                cube.filterMode + ":" + cube.wrapModeU + ":" + cube.wrapModeV + ":" + cube.wrapModeW +
                ":" + cube.anisoLevel + ":" + cube.mipMapBias.ToString("R", System.Globalization.CultureInfo.InvariantCulture) +
                ":" + pixels);
        }

        static bool ReflectionUnchanged(long id, BlendityLink link, ReflectionProbe probe)
        {
            if (!link || link.Id != id) return false;
            if (!probe) return !link.LinkedReflectionProbe && string.IsNullOrEmpty(link.LinkedReflectionStamp);
            return link.LinkedReflectionProbe == probe && link.LinkedReflectionBake == probe.bakedTexture &&
                link.LinkedReflectionCustom == probe.customBakedTexture &&
                link.LinkedReflectionStamp == ReflectionStamp(link, probe, ReceivedReflection(link));
        }

        bool CurrentReflectionOwner(GameObject go, out BlendityLink link)
        {
            link = go ? go.GetComponent<BlendityLink>() : null;
            if (!link || !root || link.ArchivedByLink || link.HiddenHelper ||
                link.gameObject.scene != UnityEngine.SceneManagement.SceneManager.GetActiveScene() ||
                !link.transform.IsChildOf(root) || !Objects.TryGetValue(link.Id, out var owner) ||
                owner != link.gameObject) return false;
            if (scope != null && (!scope.Ready || link.ProjectScope != journal ||
                !participants.Contains(link.Id) || omittedOwners.Contains(link.Id) ||
                retired.Contains(link.Id) || Deleted(link.Id) || Unlinked(link.Id))) return false;
            return true;
        }

        bool CurrentReflection(ReflectionProbe probe, out BlendityLink link)
        {
            link = null;
            return probe && CurrentReflectionOwner(probe.gameObject, out link) &&
                link.GetComponent<ReflectionProbe>() == probe;
        }

        bool CanLinkReflection(ReflectionProbe probe, out BlendityLink link)
        {
            return CurrentReflection(probe, out link) && !link.LinkedReflectionProbe &&
                string.IsNullOrEmpty(link.LinkedReflectionStamp) &&
                !link.LinkedReflectionBake && !link.LinkedReflectionCustom;
        }

        const string ReflectionFolder = "Assets/Blendity Live Link/Reflections/";

        static bool CapturedReflection(ReflectionProbe probe)
        {
            return probe.mode == ReflectionProbeMode.Custom && probe.customBakedTexture is Cubemap &&
                AssetDatabase.GetAssetPath(probe.customBakedTexture).StartsWith(ReflectionFolder, StringComparison.Ordinal);
        }

        // Blendity records +X, -X, +Y, -Y, +Z, -Z, top row first. The native
        // Unity cubemap reader in unity_lighting_ui.cpp uses these same rows.
        static Color[] CaptureFace(List<object> data, int size, int face)
        {
            var pixels = new Color[size * size];
            int index = 3 * face * pixels.Length;
            for (int i = 0; i < pixels.Length; ++i)
                pixels[i] = new Color((float)(double)data[index++], (float)(double)data[index++],
                                      (float)(double)data[index++], 1);
            return pixels;
        }

        static bool MatchesCapture(Cubemap cube, List<object> data, int size)
        {
            if (!cube || cube.width != size || !cube.isReadable) return false;
            for (int face = 0; face < 6; ++face)
                if (!cube.GetPixels((CubemapFace)face).SequenceEqual(CaptureFace(data, size, face))) return false;
            return true;
        }

        bool ReceiveReflectionCapture(long id, Dictionary<string, object> settings,
                                      Dictionary<string, object> body)
        {
            if (scope == null || !receiver.Features.ContainsKey("lighting126") ||
                !receiver.Features.ContainsKey("probes") || !LiveLinkStream.ValidReflectionCapture(body) ||
                body.GetNumber("mode") != 0 || body.GetNumber("mask") != -1)
                throw new FormatException("Unpaired or invalid reflection capture.");
            var go = Objects[id];
            if (!CurrentReflectionOwner(go, out var link) || !go.activeInHierarchy ||
                EditorApplication.isPlayingOrWillChangePlaymode || EditorApplication.isCompiling ||
                EditorApplication.isUpdating || Lightmapping.isRunning || previewOwner != null)
                throw new FormatException("Reflection owner or lighting jobs changed.");
            var probe = go.GetComponent<ReflectionProbe>();
            if (!ReflectionUnchanged(id, link, probe) ||
                (probe && (probe.bakedTexture || (probe.customBakedTexture && !ReceivedReflection(link)))))
            {
                LightingNotice = "Keeping local reflection settings or cubemap.";
                return false;
            }
            int size = (int)body.GetNumber("resolution");
            var data = body.GetDict("capture").GetList("data");
            var previous = probe ? probe.customBakedTexture as Cubemap : null;
            bool reuse = MatchesCapture(previous, data, size);
            var cube = previous;
            string path = null;
            int undo = -1;
            bool committed = false;
            try
            {
                if (!reuse)
                {
                    cube = new Cubemap(size, TextureFormat.RGBAFloat, true) {
                        name = "Blendity reflection " + id, wrapMode = TextureWrapMode.Clamp,
                        filterMode = FilterMode.Trilinear
                    };
                    for (int face = 0; face < 6; ++face)
                        cube.SetPixels(CaptureFace(data, size, face), (CubemapFace)face);
                    cube.Apply(true, false);
                    EnsureAssetFolder("Assets", "Blendity Live Link");
                    EnsureAssetFolder("Assets/Blendity Live Link", "Reflections");
                    path = AssetDatabase.GenerateUniqueAssetPath(ReflectionFolder + cube.name + ".asset");
                    if (System.IO.File.Exists(path) || System.IO.File.Exists(path + ".meta") ||
                        System.IO.Directory.Exists(path)) throw new FormatException("Reflection path already exists.");
                    AssetDatabase.CreateAsset(cube, path);
                    if (AssetDatabase.LoadMainAssetAtPath(path) != cube || !MatchesCapture(cube, data, size))
                        throw new FormatException("Reflection asset did not retain its pixels.");
                }
                // Asset callbacks may have changed the active scene or the component.
                if (!CurrentReflectionOwner(go, out var current) || current != link ||
                    go.GetComponent<ReflectionProbe>() != probe || !ReflectionUnchanged(id, link, probe))
                    throw new FormatException("Reflection owner changed during import.");
                if (reuse && ReflectionSettingsMatch(probe, settings))
                {
                    LightingNotice = "Blendity reflection unchanged.";
                    committed = true;
                    return true;
                }
                Undo.IncrementCurrentGroup();
                undo = Undo.GetCurrentGroup();
                Undo.SetCurrentGroupName("Import Blendity reflection");
                Undo.RegisterCompleteObjectUndo(link, "Import Blendity reflection");
                if (probe) Undo.RegisterCompleteObjectUndo(probe, "Import Blendity reflection");
                else Undo.AddComponent<ReflectionProbe>(go);
                if (!OnReflectionProbe(settings, cube)) throw new FormatException("Could not bind reflection.");
                Undo.CollapseUndoOperations(undo);
                Undo.IncrementCurrentGroup();
                committed = true;
                LightingNotice = "Blendity reflection imported. Save the scene.";
                return true;
            }
            catch (Exception error)
            {
                if (undo >= 0) Undo.RevertAllDownToGroup(undo);
                LightingNotice = "Reflection import failed. " + error.Message;
                return false;
            }
            finally
            {
                // The previous cube may have other users. Only discard this attempt's
                // unique, uncommitted asset after reversing the component assignment.
                if (!committed && !reuse && cube)
                {
                    if (!EditorUtility.IsPersistent(cube)) UnityEngine.Object.DestroyImmediate(cube);
                    else if (path != null && AssetDatabase.LoadMainAssetAtPath(path) == cube &&
                             (!go || !go.TryGetComponent<ReflectionProbe>(out var current) || current.customBakedTexture != cube))
                        AssetDatabase.DeleteAsset(path);
                }
            }
        }

        bool CanCaptureReflection(ReflectionProbe probe, out BlendityLink link)
        {
            return CurrentReflection(probe, out link) && probe.isActiveAndEnabled &&
                (probe.mode == ReflectionProbeMode.Baked || CapturedReflection(probe)) &&
                ReflectionUnchanged(link.Id, link, probe) &&
                !EditorApplication.isPlayingOrWillChangePlaymode && !EditorApplication.isCompiling &&
                !EditorApplication.isUpdating && !Lightmapping.isRunning && previewOwner == null &&
                SystemInfo.graphicsDeviceType != GraphicsDeviceType.Null;
        }

        public bool TryCaptureReflection(ReflectionProbe probe)
        {
            LightingNotice = "Select an unchanged linked baked probe and wait for lighting jobs to finish.";
            if (!CanCaptureReflection(probe, out var link)) return false;
            var previous = probe.bakedTexture;
            var mode = probe.mode;
            var custom = probe.customBakedTexture;
            bool captured = false;
            string createdPath = null;
            try
            {
                EnsureAssetFolder("Assets", "Blendity Live Link");
                EnsureAssetFolder("Assets/Blendity Live Link", "Reflections");
                string path = AssetDatabase.GenerateUniqueAssetPath(ReflectionFolder + "Probe " +
                    link.Id + (probe.hdr ? ".exr" : ".png"));
                if (System.IO.File.Exists(path) || System.IO.File.Exists(path + ".meta")) return false;
                Undo.RecordObjects(new UnityEngine.Object[] { probe, link }, "Capture linked reflection probe");
                LightingNotice = "Capture failed. Check the reflection asset and Unity Console.";
                if (!Lightmapping.BakeReflectionProbe(probe, path)) return false;
                createdPath = path;
                AssetDatabase.ImportAsset(path, ImportAssetOptions.ForceSynchronousImport);
                var cube = AssetDatabase.LoadAssetAtPath<Cubemap>(path);
                if (!cube || cube.width != probe.resolution) return false;
                // Unity rebuilds bakedTexture from its lighting data on load. Custom mode
                // serializes the standalone cubemap directly on the scene component.
                // The capture API may also fill a transient baked slot that disappears on reload.
                probe.bakedTexture = previous;
                probe.mode = ReflectionProbeMode.Custom;
                probe.customBakedTexture = cube;
                if (probe.customBakedTexture != cube) return false;
                EditorUtility.SetDirty(probe);
                PrefabUtility.RecordPrefabInstancePropertyModifications(probe);
                RecordReflection(link, probe);
                captured = true;
                LightingNotice = "Captured " + path + ". Save the scene.";
                return true;
            }
            catch (Exception error)
            {
                LightingNotice = "Reflection capture failed. " + error.Message;
                return false;
            }
            finally
            {
                if (!captured && probe)
                {
                    if (probe.mode != mode) probe.mode = mode;
                    if (probe.customBakedTexture != custom) probe.customBakedTexture = custom;
                    if (probe.bakedTexture != previous) probe.bakedTexture = previous;
                }
                // Only discard a newly created, successfully written but unusable capture.
                if (!captured && createdPath != null && !AssetDatabase.DeleteAsset(createdPath))
                    LightingNotice += " Check " + createdPath + " for an unused capture.";
            }
        }

        public bool TryLinkReflection(ReflectionProbe probe)
        {
            if (!CanLinkReflection(probe, out var link)) return false;
            // Keep the artist's current settings until the next source update. A local
            // edit in the meantime still invalidates the saved fingerprint.
            Undo.RecordObject(link, "Link reflection probe to Blendity");
            RecordReflection(link, probe);
            LightingNotice = "Probe linked. Reconnect to apply saved settings from Blendity.";
            return true;
        }

        static void RecordReflection(BlendityLink link, ReflectionProbe probe, bool received = false)
        {
            string stamp = probe ? ReflectionStamp(link, probe, received) : null;
            if (received && stamp == null) throw new FormatException("Missing received reflection asset.");
            var bake = probe ? probe.bakedTexture : null;
            var custom = probe ? probe.customBakedTexture : null;
            if (link.LinkedReflectionProbe == probe && link.LinkedReflectionStamp == stamp &&
                link.LinkedReflectionBake == bake && link.LinkedReflectionCustom == custom) return;
            link.LinkedReflectionProbe = probe;
            link.LinkedReflectionStamp = stamp;
            link.LinkedReflectionBake = bake;
            link.LinkedReflectionCustom = custom;
            EditorUtility.SetDirty(link);
            PrefabUtility.RecordPrefabInstancePropertyModifications(link);
            EditorSceneManager.MarkSceneDirty(link.gameObject.scene);
        }

        void ReceiveProbe(long id, ulong revision, Dictionary<string, object> body)
        {
            if (probeRevisions.TryGetValue(id, out ulong last) && revision <= last) return;
            if (!long.TryParse(body.GetString("owner"), out long owner) || owner != id ||
                !ulong.TryParse(body.GetString("revision"), out ulong sourceRevision) || sourceRevision != revision)
                throw new FormatException("probe identity");
            int kind = Photometry.Code(body, "kind", 1);
            if (body.GetBool("retire"))
            {
                if (body.Get("capture") != null) throw new FormatException("Retired probe carries a capture.");
                if (kind == 0) ForgetProbe(id);
                else if (!OnReflectionProbe(new Dictionary<string, object> { {"id", (double)id}, {"none", true} }))
                    return;
                probeRevisions[id] = revision;
                return;
            }
            Vector3 size = LightingVector(body, "size_m"), center = LightingVector(body, "center");
            if (size.x <= 0 || size.y <= 0 || size.z <= 0) throw new FormatException("probe size");
            LightingRotation(body);
            Vector3 eye = LightingVector(body, "position");
            if (kind == 1)
            {
                if (!ImportReflection(id, body, center, size, eye)) return;
            }
            else
            {
                DecodeSH(body, out var positions, out var sh);
                // A candidate is only a proposal until its topology matches at preview time.
                if (sh == null && activeProbeOwner == id) EndProbePreview();
                pendingOwner = id;
                pendingPositions = positions;
                pendingSH = sh;
                ImportedProbeBounds = new Bounds(center, size);
                probeBounds[id] = ImportedProbeBounds;
                LightingNotice = sh == null ? "Probe configuration only. Bake probes locally." :
                    "Imported " + sh.Length + " SH samples. Preview requires matching Unity probes.";
            }
            probeRevisions[id] = revision;
        }

        public bool TryPreviewProbes(Vector3[] worldPositions, SphericalHarmonicsL2[] samples, out string reason)
        {
            reason = "Use a matching baked Unity probe layout in a single loaded scene.";
            var current = LightmapSettings.lightProbes;
            if (current == null || worldPositions == null || samples == null || samples.Length == 0 ||
                samples.Length > MaxImportedProbes || samples.Length != worldPositions.Length ||
                current.count != samples.Length || UnityEngine.SceneManagement.SceneManager.sceneCount != 1 ||
                EditorApplication.isPlayingOrWillChangePlaymode || Lightmapping.isRunning ||
                (previewOwner != null && (previewOwner != this || current != previewProbes))) return false;

            if (previewProbes != null && !PreviewUnchanged())
            {
                reason = "The preview has local edits. Keeping the edited probes.";
                return false;
            }
            var index = new Dictionary<Vector3, int>();
            for (int i = 0; i < samples.Length; i++)
            {
                if (index.ContainsKey(worldPositions[i])) return false;
                index.Add(worldPositions[i], i);
                for (int c = 0; c < 3; c++)
                    for (int k = 0; k < 9; k++)
                        if (!(Math.Abs(samples[i][c, k]) <= float.MaxValue)) return false;
            }
            var positions = current.positions;
            var ordered = new SphericalHarmonicsL2[samples.Length];
            for (int i = 0; i < positions.Length; i++)
            {
                if (!index.TryGetValue(positions[i], out int source)) return false;
                ordered[i] = samples[source];
                index.Remove(positions[i]);
            }
            if (index.Count != 0) return false;

            // Never edit the lighting asset, even transiently. Retain the original object
            // and restore only if no other tool has replaced the preview.
            var copy = UnityEngine.Object.Instantiate(current);
            try
            {
                copy.hideFlags = HideFlags.HideAndDontSave;
                copy.bakedProbes = ordered;
                LightmapSettings.lightProbes = copy;
            }
            catch
            {
                UnityEngine.Object.DestroyImmediate(copy);
                throw;
            }
            if (previewProbes == null)
            {
                originalProbes = current;
                previewOwner = this;
                AssemblyReloadEvents.beforeAssemblyReload += EndProbePreview;
                UnityEditor.SceneManagement.EditorSceneManager.sceneSaving += BeforeProbeSave;
                EditorApplication.playModeStateChanged += ProbePlayChange;
                Lightmapping.bakeStarted += EndProbePreview;
                UnityEditor.SceneManagement.EditorSceneManager.sceneClosing += BeforeProbeClose;
            }
            else UnityEngine.Object.DestroyImmediate(previewProbes);
            previewProbes = copy;
            previewValues = copy.bakedProbes;
            activeProbeOwner = samples == pendingSH ? pendingOwner : 0;
            reason = null;
            return true;
        }

        bool PreviewUnchanged()
        {
            var values = previewProbes.bakedProbes;
            if (values.Length != previewValues.Length) return false;
            for (int i = 0; i < values.Length; i++)
                if (!values[i].Equals(previewValues[i])) return false;
            return true;
        }

        void BeforeProbeClose(UnityEngine.SceneManagement.Scene scene, bool removing) { EndProbePreview(); }
        void BeforeProbeSave(UnityEngine.SceneManagement.Scene scene, string path) { EndProbePreview(); }
        void ProbePlayChange(PlayModeStateChange change) { EndProbePreview(); }

        public void EndProbePreview()
        {
            if (previewOwner != this) return;
            AssemblyReloadEvents.beforeAssemblyReload -= EndProbePreview;
            UnityEditor.SceneManagement.EditorSceneManager.sceneSaving -= BeforeProbeSave;
            EditorApplication.playModeStateChanged -= ProbePlayChange;
            Lightmapping.bakeStarted -= EndProbePreview;
            UnityEditor.SceneManagement.EditorSceneManager.sceneClosing -= BeforeProbeClose;
            if (previewProbes != null && LightmapSettings.lightProbes == previewProbes)
            {
                if (PreviewUnchanged()) LightmapSettings.lightProbes = originalProbes;
                else
                {
                    previewProbes.hideFlags = HideFlags.None;
                    previewProbes = null;
                    Debug.LogWarning("Blendity kept locally edited probe data in memory. Save a copy before leaving this scene.");
                }
            }
            activeProbeOwner = 0;
            previewValues = null;
            if (previewProbes != null) UnityEngine.Object.DestroyImmediate(previewProbes);
            originalProbes = previewProbes = null;
            previewOwner = null;
        }

        readonly Dictionary<long, ulong> groupRevisions = new Dictionary<long, ulong>();

        static bool GroupFlag(Dictionary<string, object> body, string name, bool fallback)
        {
            if (!body.TryGetValue(name, out var value)) return fallback;
            return value is bool flag ? flag : throw new FormatException(name);
        }

        static bool GroupUnchanged(BlendityLink link, LightProbeGroup group)
        {
            if (!link.HasLinkedProbeGroup) return !group && !link.LinkedProbeGroup;
            return group && group == link.LinkedProbeGroup && group.enabled == link.LinkedProbeEnabled &&
                group.dering == link.LinkedProbeDering && link.LinkedProbePositions != null &&
                group.probePositions.SequenceEqual(link.LinkedProbePositions);
        }

        // Match probe_sh.h::window_factors before converting to Unity polynomial weights.
        static SphericalHarmonicsL2[] GroupSamples(List<object> rows, int count, int mode, float width)
        {
            if (rows.Count == 0) return null;
            if (rows.Count != count) throw new FormatException("group SH count");
            var weights = (float[])SHFactors.Clone();
            for (int k = 1; k < 9 && mode != 0; k++)
            {
                float angle = Mathf.PI * (k < 4 ? 1 : 2) / width;
                weights[k] *= mode == 1 ? (1 + Mathf.Cos(angle)) * .5f : Mathf.Sin(angle) / angle;
            }
            var result = new SphericalHarmonicsL2[count];
            for (int i = 0; i < count; i++)
            {
                if (!(rows[i] is List<object> row) || row.Count != 27) throw new FormatException("group SH");
                for (int j = 0; j < 27; j++)
                {
                    float value = Photometry.Element(row, j) * weights[j / 3];
                    if (float.IsInfinity(value)) throw new FormatException("group SH overflow");
                    result[i][j % 3, j / 3] = value;
                }
            }
            return result;
        }

        void ReceiveGroup(long id, ulong revision, GameObject owner, Dictionary<string, object> body)
        {
            if (!receiver.Features.ContainsKey("lighting126") || !receiver.Features.ContainsKey("probes") ||
                !GroupFlag(body, "create_native", true)) throw new FormatException("group capability");
            var link = owner.GetComponent<BlendityLink>();
            var group = owner.GetComponent<LightProbeGroup>();
            if (!link || link.Id != id || !root || !owner.transform.IsChildOf(root) || !GroupUnchanged(link, group))
            {
                LightingNotice = "Keeping local probe group changes.";
                return;
            }

            bool retire = GroupFlag(body, "retire", false);
            bool enabled = GroupFlag(body, "enabled", true);
            bool transfer = GroupFlag(body, "transfer", true);
            var settings = body.GetDict("dering");
            if (settings == null && body.ContainsKey("dering")) throw new FormatException("dering");
            int mode = settings == null ? 0 : Photometry.Code(settings, "mode", 2);
            float width = settings == null ? 4 : Photometry.Number(settings, "width", 3, 16);
            if ((!retire && !(body.Get("positions") is List<object>)) ||
                (body.ContainsKey("sh") && !(body.Get("sh") is List<object>)) ||
                (retire && (body.ContainsKey("positions") || body.ContainsKey("sh"))))
                throw new FormatException("group payload");

            var points = body.GetList("positions");
            if (points.Count > MaxImportedProbes || (points.Count > 0 && owner.transform.localToWorldMatrix.determinant == 0))
                throw new FormatException("group layout");
            var world = new Vector3[points.Count];
            var local = new Vector3[points.Count];
            var bounds = new Bounds();
            for (int i = 0; i < points.Count; i++)
            {
                if (!(points[i] is List<object> p) || p.Count != 3) throw new FormatException("group position");
                world[i] = new Vector3(Photometry.Element(p, 0), Photometry.Element(p, 1), Photometry.Element(p, 2));
                local[i] = owner.transform.InverseTransformPoint(world[i]);
                if (!(local[i].sqrMagnitude <= float.MaxValue)) throw new FormatException("group transform");
                if (i == 0) bounds.center = world[i];
                else bounds.Encapsulate(world[i]);
            }
            var samples = GroupSamples(body.GetList("sh"), points.Count, mode, width);
            if (!transfer || !enabled) samples = null;

            const string action = "Update Blendity probe group";
            Undo.RecordObject(link, action);
            if (retire)
            {
                if (group) Undo.DestroyObjectImmediate(group);
                group = null;
            }
            else
            {
                if (!group) group = Undo.AddComponent<LightProbeGroup>(owner);
                if (!group) throw new FormatException("native probe group");
                Undo.RecordObject(group, action);
                group.enabled = enabled;
                group.dering = mode != 0;
                group.probePositions = local;
                PrefabUtility.RecordPrefabInstancePropertyModifications(group);
            }
            link.LinkedProbeGroup = group;
            link.HasLinkedProbeGroup = !retire;
            link.LinkedProbeEnabled = enabled;
            link.LinkedProbeDering = mode != 0;
            link.LinkedProbePositions = local;
            PrefabUtility.RecordPrefabInstancePropertyModifications(link);
            EditorSceneManager.MarkSceneDirty(owner.scene);

            if (activeProbeOwner == id) EndProbePreview();
            if (pendingOwner == id || samples != null)
            {
                pendingOwner = samples == null ? 0 : id;
                pendingSH = samples;
                pendingPositions = samples == null ? null : world;
            }
            if (world.Length == 0) probeBounds.Remove(id);
            else probeBounds[id] = bounds;
            ImportedProbeBounds = bounds;
            LightingNotice = retire ? "Removed linked probe group." : !enabled ? "Probe group disabled." :
                world.Length == 0 ? "Cleared linked probe positions." :
                samples == null ? "Probe group imported. Bake probes locally." :
                "Probe group imported. Preview SH with a matching Unity bake.";
            groupRevisions[id] = revision;
        }

        public const string LightVolumeType = "VRCLightVolumes.LightVolumeInstance";
        public const string PointLightVolumeType = "VRCLightVolumes.PointLightVolumeInstance";
        const BindingFlags AnyStatic = BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.Static;
        static readonly Dictionary<string, Type> anyTypes = new Dictionary<string, Type>();  // (non-component types by name: the package's editor classes)

        static Type FindAnyType(string fullName)
        {
            Type found;
            if (anyTypes.TryGetValue(fullName, out found))
                return found;
            foreach (var asm in AppDomain.CurrentDomain.GetAssemblies())
                found = found ?? asm.GetType(fullName);
            return anyTypes[fullName] = found;
        }

        // Re-evaluate at hello and before application. The editor can refresh
        // packages between connections. A matching type name alone is insufficient.
        static MethodInfo VolumeWriter(Type volume)
        {
            if (volume == null) return null;
            var baker = FindAnyType("VRCLightVolumes.LightVolumeBaker");
            if (baker == null) return null;
            var package = UnityEditor.PackageManager.PackageInfo.FindForAssembly(volume.Assembly);
            var editor = UnityEditor.PackageManager.PackageInfo.FindForAssembly(baker.Assembly);
            if (package == null || package.name != "red.sim.lightvolumes" || package.version != "3.0.1" ||
                editor == null || editor.packageId != package.packageId) return null;
            var vectors = typeof(Vector3[]);
            var method = baker.GetMethod("SaveCustomProbesBaked", AnyStatic, null,
                new[] { volume, vectors, vectors, vectors, vectors, typeof(float[]), typeof(bool) }, null);
            return method != null && method.ReturnType == typeof(bool) ? method : null;
        }

        readonly Dictionary<long, (Component volume, Matrix4x4 transform)> volumeTargets =
            new Dictionary<long, (Component, Matrix4x4)>();

        static bool SupportsVolumePackage() => VolumeWriter(FindType(LightVolumeType)) != null;

        /* The package's component on `go`: found, or added as the package adds it (UdonSharp's Undo helper in a world
         * project, Unity's otherwise); `added` says which. */
        static Component PackageComponent(GameObject go, Type type, out bool added)
        {
            var have = go.GetComponent(type);
            added = have == null;
            if (have != null)
                return have;
            var udonUndo = FindAnyType("UdonSharpEditor.UdonSharpUndo");
            var add = udonUndo != null ? udonUndo.GetMethod("AddComponent", AnyStatic, null, new[] { typeof(GameObject), typeof(Type) }, null) : null;
            if (add != null)
                return add.Invoke(null, new object[] { go, type }) as Component;
            return Undo.AddComponent(go, type);
        }

        /* The package's own steps after a change: a new component registered with the scene's Manager
         * (LightVolumeSceneSetup.OnboardHierarchy makes the Manager when there is none), the data the shaders read made
         * again, and the proxy's fields to its Udon behaviour. */
        static void Register(Component c, bool added)
        {
            var setup = FindAnyType("VRCLightVolumes.LightVolumeSceneSetup");
            var onboard = added && setup != null ? setup.GetMethod("OnboardHierarchy", AnyStatic) : null;
            if (onboard != null)
                onboard.Invoke(null, new object[] { c.transform.root.gameObject, null, true });
            Refresh(c);
            EditorUtility.SetDirty(c);
        }

        /* Review 397: what the package's editor updater does after its own edits - a volume's world matrix, blend and state
         * (LightVolumeTools.ApplyRuntimeState) and a light's position, direction and cone (EditorApplyAuthoringData), the
         * Manager told - since the link's edits aren't the Inspector's and publish no change event for it to hear. */
        static void Refresh(Component c)
        {
            var tools = FindAnyType("VRCLightVolumes.LightVolumeTools");
            var apply = c.GetType().FullName == LightVolumeType && tools != null ? tools.GetMethod("ApplyRuntimeState", AnyStatic) : null;
            if (apply != null)
                apply.Invoke(null, new object[] { c, true });
            var authoring = c.GetType().GetMethod("EditorApplyAuthoringData", BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.Instance);
            if (authoring != null)
                authoring.Invoke(c, new object[] { false, false, true });
            var backend = FindAnyType("VRCLightVolumes.LightVolumeManagerEditorBackend");
            var copy = backend != null ? backend.GetMethod("CopyProxyToUdon", AnyStatic) : null;
            if (copy != null)
                copy.Invoke(null, new object[] { c });
        }

        /* A Point Light Volume switched off where VRChat sees it too (re-check 397): the proxy, its backing Udon behaviour
         * (UdonSharp copies the proxy's state only at its own setup) and the Manager, through the package's refresh. */
        static void SwitchOff(Behaviour p)
        {
            try
            {
                Undo.RecordObject(p, "Blendity Live Link");
                p.enabled = false;
                var util = FindAnyType("UdonSharpEditor.UdonSharpEditorUtility");
                var backing = util != null ? util.GetMethod("GetBackingUdonBehaviour", AnyStatic) : null;
                var udon = backing != null ? backing.Invoke(null, new object[] { p }) as Behaviour : null;
                if (udon != null)
                {
                    Undo.RecordObject(udon, "Blendity Live Link");
                    udon.enabled = false;
                }
                Refresh(p);
            }
            catch (Exception e)
            {
                Debug.LogWarning("Blendity Live Link: VRC Point Light Volume not switched off (" + (e.InnerException ?? e).Message + ")");
            }
        }

        // ------------------------------------------------------------ Blendity's bake (round 398)

        /// <summary>The last bake refused and why (tests and the window read it); "" when the last one landed.</summary>
        public string LastBakeRefusal = "";
        /// <summary>The bakes landed, by Blendity's object id: their checksums.</summary>
        public readonly Dictionary<long, uint> BakesLanded = new Dictionary<long, uint>();

        /* A volume's bake from Blendity (its floats in Unity's axes and voxel order: L0, L1 red, green, blue, then the
         * validity), saved as the package saves its own custom bakes - LightVolumeBaker.SaveCustomProbesBaked packs, dilates
         * and writes the three textures - after it is checked: the grid the volume has here, its checksum, its size, every
         * value a number; the textures it replaces copied into a Backup folder beside them first. The volume's Bake is
         * turned off so the package's bake leaves it, and its baked rotation set as the package's bake sets it. Refused:
         * nothing is written, and the console says why. */
        void OnLightVolumeBake(Dictionary<string, object> j, byte[] bin)
        {
            if (j.GetBool("await_volume_hello")) return;
            GameObject go;
            var type = FindType(LightVolumeType);
            if (type == null)
            {
                LastBakeRefusal = "VRC Light Volumes isn't in this project";
                WarnVolumeBake(LastBakeRefusal);
                return;
            }
            if (!SupportsVolumePackage())
            {
                LastBakeRefusal = LightingNotice = "Use VRC Light Volumes 3.0.1 with its custom bake API. Kept the current bake.";
                return;
            }
            long id = SceneNumber(j, "id");
            CheckOwner(id);
            if (!Objects.TryGetValue(id, out go) || go == null)
                return;  // (its object isn't here yet: it comes again at the next sync)
            var v = go.GetComponent(type);
            string why = v == null ? "no Light Volume on " + go.name :
                !Equals(Member(v, "Bake"), false) ? "Unity controls this volume's bake" :
                !volumeTargets.TryGetValue(id, out var target) || target.volume != v ||
                !target.transform.Equals(go.transform.localToWorldMatrix) || !go.transform.localToWorldMatrix.ValidTRS()
                    ? "the destination volume or transform changed. Reconnect before importing its bake"
                    : CheckBake(j, bin, v);
            if (why == null && string.IsNullOrEmpty(go.scene.path))
                why = "save the Unity scene first (the package writes its bake beside the scene)";
            var manager = Member(v, "LightVolumeManager") as Component;
            if (why == null && manager == null)
                why = "the volume has no Light Volume Manager yet (the package's setup makes one: save the scene and send again)";
            if (why == null && !CanPackScene(v, manager))
                why = "open the saved scene with its own Light Volume Manager outside Play mode and reconnect";
            uint crc = (uint)(long)j.GetNumber("crc");
            // The CRC covers only the voxel bytes. Rotation is independent metadata
            // and can differ from the object's current pose (ADR 0097).
            if (why == null && LandedCrc(v) == crc && Member(v, "InvBakedRotation") is Quaternion prior &&
                prior == Quaternion.Inverse(Rotation(j.GetFloats("rotation", 0, 0, 0, 1))))
            {
                BakesLanded[j.GetId("id")] = crc;  // (review 398: already there - a reconnect's resend writes nothing)
                LastBakeRefusal = "";
                lastVolumeBakeWarning = null;
                if (!AtlasPacked(v, manager))
                    QueueVolumeAtlas(v, manager);
                return;
            }
            if (why != null)
            {
                LastBakeRefusal = why;
                WarnVolumeBake(why);
                return;
            }
            try
            {
                SaveBake(go, v, j, bin);
                QueueVolumeAtlas(v, manager);
            }
            catch (Exception e)
            {
                LastBakeRefusal = (e.InnerException ?? e).Message;
                WarnVolumeBake(LastBakeRefusal);
            }
        }

        // SaveCustomProbesBaked writes one volume's textures. The package packs the
        // manager's complete registry separately, as it does for Pack Light Volumes.
        static readonly Dictionary<Component, Component> pendingVolumeAtlases = new Dictionary<Component, Component>();
        static string lastAtlasWarning;
        string lastVolumeBakeWarning;

        void WarnVolumeBake(string reason)
        {
            if (lastVolumeBakeWarning == reason) return;
            lastVolumeBakeWarning = reason;
            Debug.LogWarning("Blendity Live Link: Light Volume bake refused (" + reason + "). Check the scene and reconnect.");
        }

        static bool CanPackScene(Component volume, Component manager)
        {
            if (volume == null || manager == null || EditorApplication.isPlayingOrWillChangePlaymode ||
                BuildPipeline.isBuildingPlayer || Lightmapping.isRunning || PrefabStageUtility.GetCurrentPrefabStage() != null)
                return false;
            var scene = volume.gameObject.scene;
            return scene.IsValid() && scene.isLoaded && scene.path.StartsWith("Assets/", StringComparison.Ordinal) &&
                scene == manager.gameObject.scene && scene == UnityEngine.SceneManagement.SceneManager.GetActiveScene() &&
                UnityEngine.SceneManagement.SceneManager.sceneCount == 1 && (Member(volume, "LightVolumeManager") as Component) == manager;
        }

        static bool HasVolumeAtlas(Component manager)
        {
            var atlas = Member(manager, "LightVolumeAtlasBase") as Texture;
            return atlas != null && AssetDatabase.Contains(atlas);
        }

        // Earlier bridges only recorded the three input textures. A manager can
        // still point to a previous atlas after a successful texture delivery.
        static string AtlasReceipt(Component manager, string textureReceipt)
        {
            var atlas = Member(manager, "LightVolumeAtlasBase") as Texture;
            string asset = AssetDatabase.GetAssetPath(atlas);
            return "1\n" + GlobalObjectId.GetGlobalObjectIdSlow(manager) + "\n" +
                AssetDatabase.AssetPathToGUID(asset) + "\n" + textureReceipt;
        }

        static bool AtlasPacked(Component volume, Component manager)
        {
            string path = LandedPath(volume);
            return path.Length != 0 && !AtlasPending(volume) && HasVolumeAtlas(manager) &&
                System.IO.File.Exists(path + ".packed") &&
                System.IO.File.ReadAllText(path + ".packed") == AtlasReceipt(manager, System.IO.File.ReadAllText(path));
        }

        // A texture receipt and a packed atlas are separate commitments. Keep the
        // CRC for backup deduplication even when packing fails or Unity reloads.
        static bool AtlasPending(Component volume)
        {
            string path = LandedPath(volume);
            return path.Length != 0 && System.IO.File.Exists(path + ".pending");
        }

        static void MarkAtlasPending(Component volume)
        {
            string path = LandedPath(volume);
            if (path.Length == 0) return;
            System.IO.Directory.CreateDirectory(System.IO.Path.GetDirectoryName(path));
            System.IO.File.WriteAllText(path + ".pending", Guid.NewGuid().ToString("N"));
        }

        static void QueueVolumeAtlas(Component volume, Component manager)
        {
            if (!AtlasPending(volume)) MarkAtlasPending(volume);
            if (pendingVolumeAtlases.Count == 0)
                EditorApplication.delayCall += PackVolumeAtlases;
            pendingVolumeAtlases[manager] = volume;
        }

        static void PackVolumeAtlases()
        {
            EditorApplication.delayCall -= PackVolumeAtlases;
            var batch = pendingVolumeAtlases.ToArray();
            pendingVolumeAtlases.Clear();
            foreach (var entry in batch)
            {
                var manager = entry.Key;
                var volume = entry.Value;
                try
                {
                    if (!CanPackScene(volume, manager)) continue;
                    PackVolumeAtlas(manager, volume);
                }
                catch (Exception e)
                {
                    WarnAtlas((e.InnerException ?? e).Message);
                }
            }
        }

        static void WarnAtlas(string reason)
        {
            if (lastAtlasWarning == reason) return;
            lastAtlasWarning = reason;
            Debug.LogWarning("Blendity Live Link: could not pack Light Volumes (" + reason +
                "). Check the Light Volume Manager and reconnect.");
        }

        static void PackVolumeAtlas(Component manager, Component volume)
        {
            var backend = FindAnyType("VRCLightVolumes.LightVolumeManagerEditorBackend");
            var signature = new[] { manager.GetType() };
            var generate = backend?.GetMethod("GenerateAtlas", AnyStatic, null, signature, null);
            var ready = backend?.GetMethod("CanGenerateAtlas", AnyStatic, null, signature, null);
            var primary = backend?.GetMethod("GetPrimaryManager", AnyStatic, null, new[] { typeof(int).MakeByRefType() }, null);
            if (!SupportsVolumePackage() || generate == null || ready == null || primary == null)
                throw new InvalidOperationException("VRC Light Volumes 3.0.1 atlas API unavailable");
            var count = new object[] { 0 };
            if (primary.Invoke(null, count) as Component != manager || (int)count[0] != 1)
                throw new InvalidOperationException("the scene needs exactly one Light Volume Manager");
            var registered = Member(manager, "LightVolumeInstances") as Component[];
            if (registered == null || !registered.Contains(volume) ||
                registered.Any(v => v != null && v.gameObject.scene != manager.gameObject.scene))
                throw new InvalidOperationException("check which volumes are registered with this scene's manager");
            var args = new object[] { manager };
            if (!Equals(ready.Invoke(null, args), true))
                throw new InvalidOperationException("a registered volume is missing baked textures");
            var generation = backend.GetField("_atlasGenerationVersion", AnyStatic);
            var routine = backend.GetField("_atlasRoutine", AnyStatic);
            if (generation == null || routine == null)
                throw new InvalidOperationException("VRC Light Volumes 3.0.1 atlas status unavailable");
            var receipts = new Dictionary<string, string>();
            foreach (var item in registered)
            {
                if (item == null || !AtlasPending(item)) continue;
                string path = LandedPath(item) + ".pending";
                receipts[path] = System.IO.File.ReadAllText(path);
            }
            var previous = Member(manager, "LightVolumeAtlasBase") as Texture;
            string previousFile = TextureFingerprint(previous);
            generate.Invoke(null, args);
            int started = (int)generation.GetValue(null);
            // 3.0.1 saves the new base atlas on the update after the coroutine
            // completes. An old atlas may still be assigned on a failed pack.
            int persistenceUpdates = 0;
            double deadline = 0;
            double nextCheck = 0;
            void Observe()
            {
                try
                {
                    if (!CanPackScene(volume, manager) || (int)generation.GetValue(null) != started)
                    {
                        EditorApplication.update -= Observe;
                        return;
                    }
                    if (routine.GetValue(null) != null) return;
                    double now = EditorApplication.timeSinceStartup;
                    if (persistenceUpdates == 0) deadline = now + 30;
                    if (++persistenceUpdates < 2 || now < nextCheck) return;
                    nextCheck = now + 0.25;
                    if (FinishedAtlasObservation(manager, previous, previousFile, receipts, now, deadline))
                        EditorApplication.update -= Observe;
                }
                catch (Exception e)
                {
                    EditorApplication.update -= Observe;
                    WarnAtlas((e.InnerException ?? e).Message);
                }
            }
            EditorApplication.update += Observe;
        }

        // Unity may import the file several updates after the package finishes.
        static bool FinishedAtlasObservation(Component manager, Texture previous, string previousFile,
            Dictionary<string, string> receipts, double now, double deadline)
        {
            if (ConfirmAtlas(manager, previous, previousFile, receipts)) return true;
            if (now < deadline) return false;
            WarnAtlas("the new atlas was not saved");
            return true;
        }

        static bool ConfirmAtlas(Component manager, Texture previous, string previousFile, Dictionary<string, string> receipts)
        {
            var atlas = Member(manager, "LightVolumeAtlasBase") as Texture;
            if (!HasVolumeAtlas(manager) || (ReferenceEquals(atlas, previous) && TextureFingerprint(atlas) == previousFile))
                return false;
            foreach (var receipt in receipts)
            {
                if (!System.IO.File.Exists(receipt.Key) || System.IO.File.ReadAllText(receipt.Key) != receipt.Value)
                    continue;
                string path = receipt.Key.Substring(0, receipt.Key.Length - ".pending".Length);
                if (!System.IO.File.Exists(path)) continue;
                System.IO.File.WriteAllText(path + ".packed", AtlasReceipt(manager, System.IO.File.ReadAllText(path)));
                System.IO.File.Delete(receipt.Key);
            }
            lastAtlasWarning = null;
            return true;
        }

        /// <summary>Tests: why a bake would be refused, or null.</summary>
        public string CheckBakeForTest(Dictionary<string, object> j, byte[] bin, Component v) { return CheckBake(j, bin, v); }

        /* Why a bake can't be taken, or null: the grid, the size, the checksum, the numbers. */
        static string CheckBake(Dictionary<string, object> j, byte[] bin, Component v)
        {
            string error = ReceiverSession.CheckVolumeBake(j, bin);
            if (error != null) return error;
            var r = j.GetFloats("resolution", 0, 0, 0);
            int rx = (int)r[0], ry = (int)r[1], rz = (int)r[2];
            Refresh(v);  // (an adaptive grid made from the box as it is here)
            var have = (Vector3Int)v.GetType().GetField("Resolution").GetValue(v);
            if (have != new Vector3Int(rx, ry, rz))
                return "it was baked at " + rx + " x " + ry + " x " + rz + " voxels, the volume here has " + have.x + " x " + have.y + " x " + have.z + " (bake again in Blendity)";
            return null;
        }

        void SaveBake(GameObject go, Component v, Dictionary<string, object> j, byte[] bin)
        {
            var r = j.GetFloats("resolution", 0, 0, 0);
            int n = (int)r[0] * (int)r[1] * (int)r[2];
            var l0 = Vectors(bin, 0, n);
            var l1r = Vectors(bin, n * 12, n);
            var l1g = Vectors(bin, n * 24, n);
            var l1b = Vectors(bin, n * 36, n);
            var validity = new float[n];
            Buffer.BlockCopy(bin, n * 48, validity, 0, n * 4);
            var save = VolumeWriter(v.GetType());
            if (save == null)
                throw new MissingMethodException("VRCLightVolumes.LightVolumeBaker", "SaveCustomProbesBaked");
            BackUp(v);
            /* The Manager's own settings, as the package's bake takes them (review 398): its dilation and its denoise. */
            var manager = Member(v, "LightVolumeManager");
            object dilate = Member(manager, "DilateInvalidProbes"), denoise = Member(manager, "Denoise");
            bool useValidity = !(dilate is bool) || (bool)dilate;
            if (!(bool)save.Invoke(null, new object[] { v, l0, l1r, l1g, l1b, useValidity ? validity : null, denoise is bool && (bool)denoise }))
                throw new InvalidOperationException("the package didn't save it (its console message says why)");
            SetMember(v, "Bake", false);
            /* The rotation the volume had when Blendity baked it (its L1 is in world axes), as the package's bake sets it. */
            SetMember(v, "InvBakedRotation", Quaternion.Inverse(Rotation(j.GetFloats("rotation", 0, 0, 0, 1))));
            Refresh(v);
            LastBakeRefusal = "";
            lastVolumeBakeWarning = null;
            uint crc = (uint)(long)j.GetNumber("crc");
            BakesLanded[j.GetId("id")] = crc;
            MarkAtlasPending(v);
            RecordLanded(v, crc);
            Debug.Log("Blendity Live Link: " + go.name + "'s Light Volume baked in Blendity (" + r[0] + " x " + r[1] + " x " + r[2] + " voxels)");
        }

        static Vector3[] Vectors(byte[] bin, int at, int n)
        {
            var v = new Vector3[n];
            for (int i = 0; i < n; i++, at += 12)
                v[i] = new Vector3(BitConverter.ToSingle(bin, at), BitConverter.ToSingle(bin, at + 4), BitConverter.ToSingle(bin, at + 8));
            return v;
        }

        static object Member(object o, string name)
        {
            var f = o != null ? o.GetType().GetField(name, BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.Instance) : null;
            return f != null ? f.GetValue(o) : null;
        }

        /* Which of Blendity's bakes a volume's textures hold: its checksum, kept in the project's Library (never in
         * Assets) by Texture0's GUID; null when they aren't one of Blendity's (Unity's own bake, or none). */
        static string LandedPath(Component v)
        {
            var tex = Member(v, "Texture0") as UnityEngine.Object;
            string guid = tex != null ? AssetDatabase.AssetPathToGUID(AssetDatabase.GetAssetPath(tex)) : "";
            return string.IsNullOrEmpty(guid) ? "" : System.IO.Path.Combine("Library", "BlendityLightVolumes", guid + ".crc");
        }

        /* The textures as they are on disk: their sizes and times (re-check 398: Unity's own bake writes the same files under
         * the same GUID - a record of Blendity's bake only counts while the textures are the ones it wrote). */
        static string TextureFingerprint(UnityEngine.Object tex)
        {
            string file = tex != null ? AssetDatabase.GetAssetPath(tex) : "";
            var info = file.Length > 0 ? new System.IO.FileInfo(file) : null;
            return info != null && info.Exists ? info.Length + "@" + info.LastWriteTimeUtc.Ticks : "-";
        }

        static string Fingerprint(Component v)
        {
            var parts = new List<string>();
            for (int k = 0; k < 3; k++)
            {
                var tex = Member(v, "Texture" + k) as UnityEngine.Object;
                parts.Add(TextureFingerprint(tex));
            }
            return string.Join(",", parts);
        }

        static uint? LandedCrc(Component v)
        {
            string path = LandedPath(v);
            if (path.Length == 0 || !System.IO.File.Exists(path))
                return null;
            var lines = System.IO.File.ReadAllLines(path);
            uint crc;
            return lines.Length == 2 && lines[1] == Fingerprint(v) && uint.TryParse(lines[0].Trim(), out crc) ? crc : (uint?)null;
        }

        static void RecordLanded(Component v, uint crc)
        {
            string path = LandedPath(v);
            if (path.Length == 0)
                return;
            System.IO.Directory.CreateDirectory(System.IO.Path.GetDirectoryName(path));
            System.IO.File.WriteAllLines(path, new[] { crc.ToString(), Fingerprint(v) });
        }

        /* The volume's current textures - Unity's own bake - copied to <their folder>/Backup before they are replaced, never
         * deleted; an earlier bake of Blendity's isn't (review 398: every resend had added three copies). */
        static void BackUp(Component v)
        {
            if (LandedCrc(v).HasValue)
                return;
            string stamp = DateTime.Now.ToString("yyyyMMdd-HHmmss");
            for (int k = 0; k < 3; k++)
            {
                var tex = v.GetType().GetField("Texture" + k).GetValue(v) as UnityEngine.Object;
                string path = tex != null ? AssetDatabase.GetAssetPath(tex) : "";
                if (string.IsNullOrEmpty(path))
                    continue;
                string dir = System.IO.Path.GetDirectoryName(path).Replace('\\', '/');
                if (!AssetDatabase.IsValidFolder(dir + "/Backup"))
                    AssetDatabase.CreateFolder(dir, "Backup");
                string backup = AssetDatabase.GenerateUniqueAssetPath(dir + "/Backup/" +
                    System.IO.Path.GetFileNameWithoutExtension(path) + "_" + stamp + System.IO.Path.GetExtension(path));
                if (!AssetDatabase.CopyAsset(path, backup))
                    throw new System.IO.IOException("Could not back up " + path + ". Kept the existing volume.");
            }
        }

        public static uint Crc32(byte[] data) { return ReceiverSession.Crc32(data); }

        /* A linked object moved: its volume's or light's package data with it. */
        static void RefreshMoved(GameObject go)
        {
            foreach (var name in new[] { LightVolumeType, PointLightVolumeType })
            {
                var type = FindType(name);
                var c = type != null ? go.GetComponent(type) : null;
                if (c == null)
                    continue;
                try { Refresh(c); }
                catch (Exception e) { Debug.LogWarning("Blendity Live Link: VRC Light Volumes not updated (" + (e.InnerException ?? e).Message + ")"); }
            }
        }

        void OnLightVolume(Dictionary<string, object> j)
        {
            GameObject go;
            var type = FindType(LightVolumeType);
            long id = SceneNumber(j, "id");
            CheckOwner(id);
            volumeTargets.Remove(id);
            if (j.GetBool("none")) return;
            if (type == null)
            {
                LightingNotice = "VRC Light Volumes is missing. Install version 3.0.1 and reconnect.";
                return;
            }
            if (!SupportsVolumePackage())
            {
                LightingNotice = "VRC Light Volumes 3.0.1 and its custom bake API are required. Kept existing settings.";
                return;
            }
            if (!Objects.TryGetValue(id, out go) || go == null) return;
            if (!ReceiverSession.VolumeSettings(j, out bool sourceBake))
            {
                LightingNotice = "Invalid Light Volume settings. Kept the current volume.";
                return;
            }
            try
            {
                bool added;
                var v = PackageComponent(go, type, out added);
                if (v == null)
                    return;
                SetMember(v, "IsDynamic", j.GetBool("dynamic"));
                SetMember(v, "IsAdditive", j.GetBool("additive"));
                var c = j.GetFloats("color", 1, 1, 1);
                SetMember(v, "Color", new Color(c[0], c[1], c[2]).gamma);  // (Live Link's colours are linear)
                SetMember(v, "Intensity", (float)j.GetNumber("intensity", 1));
                SetMember(v, "SmoothBlending", (float)j.GetNumber("smooth_blending", 0.25));
                SetMember(v, "Exposure", (float)j.GetNumber("exposure", 0));
                SetMember(v, "Shadows", (float)j.GetNumber("shadows", 0));
                SetMember(v, "Highlights", (float)j.GetNumber("highlights", 0));
                SetMember(v, "Bake", j.GetBool("bake", true));  // (off when Blendity bakes it: the package's bake leaves it)
                SetMember(v, "AdaptiveResolution", j.GetBool("adaptive", true));
                SetMember(v, "VoxelsPerUnit", (float)j.GetNumber("voxels_per_unit", 3));
                var r = j.GetFloats("resolution", 16, 16, 16);
                SetMember(v, "Resolution", new Vector3Int(Mathf.Max(1, (int)r[0]), Mathf.Max(1, (int)r[1]), Mathf.Max(1, (int)r[2])));
                Register(v, added);
                if (sourceBake && Equals(Member(v, "Bake"), false))
                    volumeTargets[id] = (v, go.transform.localToWorldMatrix);
            }
            catch (Exception e)
            {
                Debug.LogWarning("Blendity Live Link: VRC Light Volume not set up (" + (e.InnerException ?? e).Message + ")");
            }
        }

        /* A light with Light Volume on: the package's Point Light Volume beside Unity's light - point, spot or area, its
         * colour, a brightness at Unity's Intensity 1 being the package's default 100, a spot's half angle in radians (an
         * area's size is its object's scale there: the package takes it from the transform). Turned off - or the light
         * directional - the link's one is switched off, kept (review 397: it had gone on lighting the world). */
        void OnLightVolumeLight(GameObject go, Dictionary<string, object> j, string type)
        {
            var fields = j.GetDict("fields");
            var plType = FindType(PointLightVolumeType);
            if (plType == null || fields == null || !SupportsVolumePackage())
                return;
            bool on = fields.GetBool("Light Volume") && type != "directional";
            var have = go.GetComponent(plType) as Behaviour;
            if (!on)
            {
                if (have != null && have.enabled)
                    SwitchOff(have);
                return;
            }
            try
            {
                bool added;
                var p = PackageComponent(go, plType, out added);
                if (p == null)
                    return;
                var behaviour = p as Behaviour;
                if (behaviour != null)
                    behaviour.enabled = true;
                SetMember(p, "LightType", type == "spot" ? 1 : type == "area" ? 2 : 0);
                var c = j.GetFloats("color", 1, 1, 1);
                SetMember(p, "Color", new Color(c[0], c[1], c[2]).gamma);
                SetMember(p, "Intensity", (float)j.GetNumber("intensity", 1) * 100f);
                SetMember(p, "Angle", (float)j.GetNumber("spot_angle", 30) * 0.5f * Mathf.Deg2Rad);
                Register(p, added);
            }
            catch (Exception e)
            {
                Debug.LogWarning("Blendity Live Link: VRC Point Light Volume not set up (" + (e.InnerException ?? e).Message + ")");
            }
        }
    }
}
