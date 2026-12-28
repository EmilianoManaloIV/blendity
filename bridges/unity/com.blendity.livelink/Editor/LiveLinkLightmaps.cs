// SPDX-License-Identifier: GPL-2.0-or-later
// Task 0836. Page bytes, binding and GLB arrive on one ordered stream;
// only the matching mesh completion can consume a binding.
using System;
using System.Collections.Generic;
using System.IO;
using System.Security.Cryptography;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;

namespace Blendity.LiveLink
{
    public sealed partial class LiveLinkApplier
    {
        const string LightmapFolder = "Assets/Blendity Live Link/Lightmaps";
        // Never compact the global array: native and additive-scene indices must remain unchanged.
        // Only a trailing, unreferenced slot appended by this bridge can be released.
        static readonly Dictionary<int, Texture2D> appended = new Dictionary<int, Texture2D>();
        readonly Dictionary<string, Texture2D> pages = new Dictionary<string, Texture2D>();
        readonly Dictionary<long, (string page, string token)> bindings = new Dictionary<long, (string, string)>();

        readonly Dictionary<string, long[]> directLights = new Dictionary<string, long[]>();
        readonly Dictionary<BlendityLink, int> lightUsers = new Dictionary<BlendityLink, int>();

        void DropPage(string key)
        {
            // A future reuse of this page ID cannot authorize an older pending mesh.
            if (!pages.Remove(key)) return;
            var stale = new List<long>();
            foreach (var pair in bindings)
                if (pair.Value.page == key) stale.Add(pair.Key);
            foreach (long id in stale) bindings.Remove(id);
            directLights.Remove(key);
        }

        static bool LinkedOutput(LightBakingOutput output)
        {
            return output.isBaked && output.lightmapBakeType == LightmapBakeType.Mixed &&
                output.mixedLightingMode == MixedLightingMode.Subtractive &&
                output.occlusionMaskChannel == -1 && output.probeOcclusionLightIndex == -1;
        }

        static bool CanMix(BlendityLink link)
        {
            if (!link || link.Kind != "light") return false;
            var light = link.GetComponent<Light>();
            if (!light) return false;
            var output = light.bakingOutput;
            return !output.isBaked || (link.UsesLinkedBake && LinkedOutput(output));
        }

        internal static bool CompatiblePipeline(bool direct)
        {
            var pipeline = UnityEngine.Rendering.GraphicsSettings.currentRenderPipeline;
            string issue = NativeBake.ImportIssue(pipeline ? pipeline.GetType().Name : "", direct, false, false);
            if (issue == null) return true;
            Debug.LogWarning(issue);
            return false;
        }

        static bool SupportsSavedDirect(BlendityLink[] sources)
        {
            if (sources == null || !CompatiblePipeline(sources.Length != 0)) return false;
            foreach (var source in sources)
                if (!CanMix(source)) return MissingLight();
            return true;
        }

        static bool MissingLight()
        {
            Debug.LogWarning("A linked direct light is missing or already baked by Unity. Verify the source lights, " +
                "or choose " + NativeBake.ImportMenu + " to keep native lighting separate.");
            return false;
        }

        static string OverrideKey(Scene scene) => "Blendity.OverrideLightmaps." +
            Application.dataPath + "." + AssetDatabase.AssetPathToGUID(scene.path);

        internal static bool CanOverrideIn(Scene scene) =>
            scene.IsValid() && scene.isLoaded && scene == SceneManager.GetActiveScene() &&
            SceneManager.sceneCount == 1 && !Lightmapping.isRunning && !EditorApplication.isPlayingOrWillChangePlaymode &&
            PrefabStageUtility.GetCurrentPrefabStage() == null && scene.path.StartsWith("Assets/", StringComparison.Ordinal) &&
            !string.IsNullOrEmpty(AssetDatabase.AssetPathToGUID(scene.path));

        internal static bool OverrideEnabled(Scene scene) =>
            CanOverrideIn(scene) && EditorPrefs.GetBool(OverrideKey(scene), false);

        internal static void SetOverride(Scene scene, bool enabled)
        {
            if (!CanOverrideIn(scene)) return;
            if (enabled) EditorPrefs.SetBool(OverrideKey(scene), true);
            else EditorPrefs.DeleteKey(OverrideKey(scene));
        }

        bool ValidDirectOwner(long id, bool replace)
        {
            if (!Objects.TryGetValue(id, out var go) || !go) return false;
            var link = go.GetComponent<BlendityLink>();
            return CanMix(link) || (replace && link && link.Id == id && link.Kind == "light" &&
                go.transform.IsChildOf(root) && go.GetComponent<Light>());
        }

        // Called only after validating the incoming bake. Unity has one scene-wide
        // lightmap mode. Never reinterpret directional slots as color-only pages.
        static bool NeedsSceneDetach() => Lightmapping.lightingDataAsset ||
            (LightmapSettings.lightmaps.Length > 0 && LightmapSettings.lightmapsMode != LightmapsMode.NonDirectional);

        // The atlas Undo group covers its linked targets. Preserve the global state and
        // unrelated slots separately in case a later chart fails after a directional bake.
        sealed class NativeLightingSnapshot
        {
            readonly LightingDataAsset asset = Lightmapping.lightingDataAsset;
            readonly LightmapsMode mode = LightmapSettings.lightmapsMode;
            readonly LightmapData[] maps = LightmapSettings.lightmaps;
            readonly Dictionary<int, Texture2D> slots = new Dictionary<int, Texture2D>(appended);
            readonly Dictionary<Renderer, int> renderers = new Dictionary<Renderer, int>();
            readonly Dictionary<Terrain, int> terrains = new Dictionary<Terrain, int>();

            internal NativeLightingSnapshot(Scene scene)
            {
                if (!NeedsSceneDetach()) return;
                foreach (var obj in scene.GetRootGameObjects())
                {
                    foreach (var r in obj.GetComponentsInChildren<Renderer>(true))
                        if (r.lightmapIndex >= 0) renderers[r] = r.lightmapIndex;
                    foreach (var t in obj.GetComponentsInChildren<Terrain>(true))
                        if (t.lightmapIndex >= 0) terrains[t] = t.lightmapIndex;
                }
            }

            internal void Restore()
            {
                if (Lightmapping.lightingDataAsset != asset) Lightmapping.lightingDataAsset = asset;
                LightmapSettings.lightmapsMode = mode;
                LightmapSettings.lightmaps = maps;
                appended.Clear();
                foreach (var item in slots) appended.Add(item.Key, item.Value);
                foreach (var item in renderers) if (item.Key) item.Key.lightmapIndex = item.Value;
                foreach (var item in terrains) if (item.Key) item.Key.lightmapIndex = item.Value;
            }
        }

        void OverrideNativeLighting(GameObject go, long[] direct)
        {
            var scene = go.scene;
            if (NeedsSceneDetach())
            {
                foreach (var obj in scene.GetRootGameObjects())
                {
                    foreach (var r in obj.GetComponentsInChildren<Renderer>(true))
                        if (r.lightmapIndex >= 0) r.lightmapIndex = -1;
                    foreach (var t in obj.GetComponentsInChildren<Terrain>(true))
                        if (t.lightmapIndex >= 0) t.lightmapIndex = -1;
                }
                Lightmapping.lightingDataAsset = null;
                LightmapSettings.lightmaps = Array.Empty<LightmapData>();
                LightmapSettings.lightmapsMode = LightmapsMode.NonDirectional;
                appended.Clear();
                Debug.Log("Blendity detached native scene lighting for the incoming bake.", go);
            }
            var renderer = go.GetComponent<MeshRenderer>();
            renderer.lightmapIndex = -1;
            renderer.lightmapScaleOffset = new Vector4(1, 1, 0, 0);
            renderer.receiveGI = ReceiveGI.Lightmaps;
            PrefabUtility.RecordPrefabInstancePropertyModifications(renderer);
            foreach (long id in direct)
            {
                var link = Objects[id].GetComponent<BlendityLink>();
                if (CanMix(link)) continue;
                var light = link.GetComponent<Light>();
                bool tracked = StillLinked(id, light);
                light.bakingOutput = new LightBakingOutput {
                    isBaked = false, lightmapBakeType = LightmapBakeType.Realtime,
                    occlusionMaskChannel = -1, probeOcclusionLightIndex = -1
                };
                link.UsesLinkedBake = false;
                if (tracked) Stamp(id, light);
            }
            EditorSceneManager.MarkSceneDirty(scene);
        }

        bool SupportsDirect(string page, bool replace = false)
        {
            if (!CompatiblePipeline(directLights[page].Length != 0)) return false;
            foreach (long id in directLights[page])
                if (!ValidDirectOwner(id, replace))
                    return MissingLight();
            return true;
        }

        // Only run on the isolated duplicate. Never clear or delete a shared LightingDataAsset.
        internal static void PrepareBlendityLighting(Scene scene)
        {
            DetachForNativeBake(scene);
            Lightmapping.lightingDataAsset = null;
            LightmapSettings.lightmaps = Array.Empty<LightmapData>();
            LightmapSettings.lightmapsMode = LightmapsMode.NonDirectional;
            appended.Clear();
            foreach (var rootObject in scene.GetRootGameObjects())
            {
                // An unrelated native renderer must not accidentally use an incoming slot.
                foreach (var r in rootObject.GetComponentsInChildren<Renderer>(true))
                    if (r.lightmapIndex >= 0) r.lightmapIndex = -1;
                foreach (var terrain in rootObject.GetComponentsInChildren<Terrain>(true))
                    if (terrain.lightmapIndex >= 0) terrain.lightmapIndex = -1;
                foreach (var link in rootObject.GetComponentsInChildren<BlendityLink>(true))
                {
                    // StoreMesh updates the GUID's asset in place. A scene copy must acquire its own.
                    for (int level = 0; level < MaxLevels; ++level)
                        if (!string.IsNullOrEmpty(link.MeshAssetGuid(level))) link.SetMeshAssetGuid(level, null);
                    var renderer = link.GetComponent<MeshRenderer>();
                    if (renderer)
                    {
                        renderer.lightmapIndex = -1;
                        renderer.lightmapScaleOffset = new Vector4(1, 1, 0, 0);
                        renderer.receiveGI = ReceiveGI.Lightmaps;
                        EditorUtility.SetDirty(renderer);
                        PrefabUtility.RecordPrefabInstancePropertyModifications(renderer);
                    }
                    var lamp = link.Kind == "light" ? link.GetComponent<Light>() : null;
                    if (lamp)
                    {
                        lamp.bakingOutput = new LightBakingOutput {
                            isBaked = false, lightmapBakeType = LightmapBakeType.Realtime,
                            occlusionMaskChannel = -1, probeOcclusionLightIndex = -1
                        };
                        link.UsesLinkedBake = false;
                        link.LightingCopyStamp = LightStamp(link.Id, EditorJsonUtility.ToJson(lamp));
                        Stamp(link.Id, lamp);
                        EditorUtility.SetDirty(lamp);
                        PrefabUtility.RecordPrefabInstancePropertyModifications(lamp);
                    }
                    EditorUtility.SetDirty(link);
                    PrefabUtility.RecordPrefabInstancePropertyModifications(link);
                }
            }
        }

        // Only in the copy. Prevent automatic restoration over native lighting.
        internal static void DetachForNativeBake(Scene scene)
        {
            foreach (var rootObject in scene.GetRootGameObjects())
                foreach (var link in rootObject.GetComponentsInChildren<BlendityLink>(true))
                {
                    SetDirectBake(link, false);
                    if (!link.BakedPage && !link.BakedMesh) continue;
                    DetachSlot(link);
                    link.BakedPage = null;
                    link.BakedMesh = null;
                    link.BakedGeometry = null;
                    link.BakedDirectLights = null;
                    EditorUtility.SetDirty(link);
                    PrefabUtility.RecordPrefabInstancePropertyModifications(link);
                }
        }

        // Mixed Subtractive excludes direct light from lightmapped surfaces only. Leave
        // Light.enabled, intensity, masks, user bake settings and unlinked lights untouched.
        static void SetDirectBake(BlendityLink link, bool apply)
        {
            if (!link || link.Kind != "light") return;
            var light = link.GetComponent<Light>();
            if (!light) return;
            var output = light.bakingOutput;
            bool tracked = StillLinked(link.Id, light);
            if (apply)
            {
                if (!CanMix(link) || LinkedOutput(output)) return;
                if (!link.UsesLinkedBake)
                {
                    link.OriginalBakeType = output.lightmapBakeType;
                    link.OriginalMixedMode = output.mixedLightingMode;
                    link.OriginalMaskChannel = output.occlusionMaskChannel;
                    link.OriginalProbeIndex = output.probeOcclusionLightIndex;
                }
                light.bakingOutput = new LightBakingOutput {
                    isBaked = true, lightmapBakeType = LightmapBakeType.Mixed,
                    mixedLightingMode = MixedLightingMode.Subtractive,
                    occlusionMaskChannel = -1, probeOcclusionLightIndex = -1
                };
            }
            else
            {
                if (!link.UsesLinkedBake) return;
                if (LinkedOutput(output))
                    light.bakingOutput = new LightBakingOutput {
                        isBaked = false, lightmapBakeType = link.OriginalBakeType,
                        mixedLightingMode = link.OriginalMixedMode,
                        occlusionMaskChannel = link.OriginalMaskChannel, probeOcclusionLightIndex = link.OriginalProbeIndex
                    };
            }
            link.UsesLinkedBake = apply;
            if (tracked) Stamp(link.Id, light);
            EditorUtility.SetDirty(light);
            EditorUtility.SetDirty(link);
            PrefabUtility.RecordPrefabInstancePropertyModifications(light);
            PrefabUtility.RecordPrefabInstancePropertyModifications(link);
            MeshSceneChanged(link.gameObject);
        }

        void OverridePage(GameObject go, Mesh mesh, string page)
        {
            var snapshot = new NativeLightingSnapshot(go.scene);
            var renderer = go.GetComponent<MeshRenderer>();
            int index = renderer.lightmapIndex;
            var scale = renderer.lightmapScaleOffset;
            var gi = renderer.receiveGI;
            var lights = new Dictionary<Light, LightBakingOutput>();
            foreach (long id in directLights[page])
            {
                var light = Objects[id].GetComponent<Light>();
                lights[light] = light.bakingOutput;
            }
            try
            {
                OverrideNativeLighting(go, directLights[page]);
                ApplyPage(go, mesh, page);
                if (go.GetComponent<BlendityLink>().BakedPage != pages[page])
                    throw new InvalidOperationException("Could not apply the incoming bake.");
            }
            catch
            {
                snapshot.Restore();
                renderer.lightmapIndex = index;
                renderer.lightmapScaleOffset = scale;
                renderer.receiveGI = gi;
                foreach (var item in lights) if (item.Key) item.Key.bakingOutput = item.Value;
                throw;
            }
        }

        void ResetLightmaps()
        {
            pages.Clear();
            directLights.Clear();
            lightUsers.Clear();
            foreach (var go in Objects.Values)
                if (go) SetDirectBake(go.GetComponent<BlendityLink>(), false);
            bindings.Clear();
            foreach (var go in Objects.Values)
                if (go) ClearPage(go);
        }

        void BindPage(Dictionary<string, object> j)
        {
            long id = SceneNumber(j, "id");
            CheckOwner(id);
            if (!Objects.TryGetValue(id, out var go) || !go) return;
            bindings.Remove(id);
            // A committed atlas owns this renderer until its clear or a full sync.
            // Even a legacy unbind would detach the page before delta validation.
            if (charts.ContainsKey(id)) return;
            // Only an explicit empty page clears lighting. A replacement must first
            // pass OnMesh's token, direct light, chart and renderer checks.
            if (!(j.Get("page") is string page)) return;
            if (page.Length == 0) { ClearPage(go); return; }
            string token = j.GetString("binding");
            if (token.Length > 0 && pages.ContainsKey(page))
                bindings[id] = (page, token);
        }

        bool ExpectsPage(long id, string page, string token)
        {
            return bindings.TryGetValue(id, out var expected) && expected.page == page &&
                   expected.token == token && pages.TryGetValue(page, out var asset) && asset;
        }

        static bool ValidChart(GlbMesh gm)
        {
            if (gm.VertexCount == 0 || gm.LightmapUvs.Count != gm.VertexCount * 2) return false;
            foreach (float value in gm.LightmapUvs)
                if (!(value >= 0 && value <= 1)) return false;
            return true;
        }

        void ReadPage(Dictionary<string, object> j, byte[] bytes)
        {
            string key = j.GetString("page");
            double w = j.GetNumber("width"), h = j.GetNumber("height");
            if (key.Length == 0 || key.Length > 20) throw new FormatException("Invalid lightmap page");
            // Retire the pending association only. Installed textures remain on
            // their renderers until a matching replacement mesh is ready.
            DropPage(key);
            if (!(w >= 1 && w <= 2048 && h >= 1 && h <= 2048) ||
                w != (int)w || h != (int)h || bytes == null || bytes.Length != w * h * 12)
                throw new FormatException("Invalid Live Link lightmap dimensions");
            var ids = new HashSet<long>();
            if (j.TryGetValue("directLights", out var raw) && !(raw is List<object>))
                throw new FormatException("Invalid Live Link direct light list");
            foreach (var item in j.GetList("directLights"))
            {
                if (!(item is double id) || !(id > 0 && id <= 9007199254740991 && id == (long)id))
                    throw new FormatException("Invalid Live Link direct light id");
                ids.Add((long)id);
            }
            var direct = new long[ids.Count];
            ids.CopyTo(direct);
            // Native Lightmap::sample and Unity texture memory both address row zero at v = 0.
            // Preserve linear radiance above one. Alpha is one, never an RGBM multiplier.
            var rgba = new byte[bytes.Length / 12 * 16];
            for (int i = 0, k = 0; i < bytes.Length; i += 12, k += 16)
            {
                for (int jx = i; jx < i + 12; jx += 4)
                {
                    float channel = BitConverter.ToSingle(bytes, jx);
                    if (float.IsNaN(channel) || float.IsInfinity(channel))
                        throw new FormatException("Non-finite Live Link lightmap texel");
                }
                Buffer.BlockCopy(bytes, i, rgba, k, 12);
                rgba[k + 14] = 128;
                rgba[k + 15] = 63;
            }
            // Content-addressed assets can be shared across renderers and saved scenes.
            // Even a file with the expected name is never overwritten.
            string digest;
            using (var sha = SHA256.Create())
                digest = BitConverter.ToString(sha.ComputeHash(bytes)).Replace("-", "");
            EnsureAssetFolder("Assets", "Blendity Live Link");
            EnsureAssetFolder("Assets/Blendity Live Link", "Lightmaps");
            string stem = "Lightmap " + (int)w + "x" + (int)h + " " + digest;
            string path = LightmapFolder + "/" + stem + ".asset";
            var texture = AssetDatabase.LoadMainAssetAtPath(path) as Texture2D;
            if (texture && texture.isReadable && texture.width == w && texture.height == h &&
                texture.format == TextureFormat.RGBAFloat && texture.wrapMode == TextureWrapMode.Clamp &&
                texture.filterMode == FilterMode.Bilinear && SamePixels(texture.GetRawTextureData(), rgba))
            {
                directLights[key] = direct;
                pages[key] = texture;
                return;
            }
            if (File.Exists(path) || Directory.Exists(path) || AssetDatabase.GenerateUniqueAssetPath(path) != path)
            {
                Debug.LogWarning("Live Link kept an existing file at " + path + ". Move it before reconnecting to import this page.");
                return;
            }
            texture = new Texture2D((int)w, (int)h, TextureFormat.RGBAFloat, false, true)
            {
                name = stem, wrapMode = TextureWrapMode.Clamp, filterMode = FilterMode.Bilinear
            };
            try
            {
                texture.LoadRawTextureData(rgba);
                texture.Apply(false, false);
                AssetDatabase.CreateAsset(texture, path);
                if (AssetDatabase.LoadMainAssetAtPath(path) != texture)
                    throw new IOException("Could not store " + path);
                directLights[key] = direct;
                pages[key] = texture;
            }
            finally
            {
                if (texture && !EditorUtility.IsPersistent(texture)) UnityEngine.Object.DestroyImmediate(texture);
            }
        }

        static bool SamePixels(byte[] a, byte[] b)
        {
            if (a.Length != b.Length) return false;
            for (int i = 0; i < a.Length; i++) if (a[i] != b[i]) return false;
            return true;
        }

        static void DetachSlot(BlendityLink link)
        {
            var renderer = link.GetComponent<MeshRenderer>();
            var maps = LightmapSettings.lightmaps;
            if (renderer && link.BakedPage && (uint)renderer.lightmapIndex < maps.Length &&
                LightmapSettings.lightmapsMode == LightmapsMode.NonDirectional &&
                maps[renderer.lightmapIndex]?.lightmapColor == link.BakedPage &&
                !maps[renderer.lightmapIndex].lightmapDir && !maps[renderer.lightmapIndex].shadowMask)
            {
                renderer.lightmapIndex = -1;
                EditorUtility.SetDirty(renderer);
            }
        }

        void ClearPage(GameObject go)
        {
            var link = go.GetComponent<BlendityLink>();
            if (!link || (!link.BakedPage && !link.BakedMesh)) return;
            DetachSlot(link);
            // Batch global lookups across all objects sharing a page.
            QueueLighting(trim: true);
            if (link.BakedDirectLights != null)
                foreach (var source in link.BakedDirectLights)
                {
                    if (!source || !lightUsers.TryGetValue(source, out int count)) continue;
                    if (count > 1) lightUsers[source] = count - 1;
                    else
                    {
                        lightUsers.Remove(source);
                        SetDirectBake(source, false);
                    }
                }
            link.BakedDirectLights = null;
            link.BakedGeometry = null;
            link.BakedPage = null;
            link.BakedMesh = null;
            EditorUtility.SetDirty(link);
            PrefabUtility.RecordPrefabInstancePropertyModifications(link);
            MeshSceneChanged(go);
        }

        static void TrimUnusedPages()
        {
            var maps = LightmapSettings.lightmaps;
            int length = maps.Length;
            if (length == 0 || !appended.ContainsKey(length - 1)) return;
            var used = new HashSet<int>();
            foreach (var renderer in UnityEngine.Object.FindObjectsOfType<Renderer>(true)) used.Add(renderer.lightmapIndex);
            foreach (var terrain in UnityEngine.Object.FindObjectsOfType<Terrain>(true)) used.Add(terrain.lightmapIndex);
            while (length > 0 && !used.Contains(length - 1) && appended.TryGetValue(length - 1, out var page) && page)
            {
                var map = maps[length - 1];
                if (map == null || map.lightmapColor != page || map.lightmapDir || map.shadowMask) break;
                appended.Remove(--length);
            }
            if (length == maps.Length) return;
            Array.Resize(ref maps, length);
            LightmapSettings.lightmaps = maps;
        }

        void ApplyPage(GameObject go, Mesh mesh, string page)
        {
            var link = go.GetComponent<BlendityLink>();
            if (!link || !mesh || !Install(go, pages[page])) return;
            link.BakedPage = pages[page];
            link.BakedMesh = mesh;
            link.BakedGeometry = GeometrySignature(mesh);
            link.BakedTransform = go.transform.localToWorldMatrix;
            var sources = new List<BlendityLink>();
            foreach (long id in directLights[page])
            {
                if (!Objects.TryGetValue(id, out var lamp) || !lamp) continue;
                var source = lamp.GetComponent<BlendityLink>();
                if (!source || source.Kind != "light") continue;
                lightUsers.TryGetValue(source, out int count);
                lightUsers[source] = count + 1;
                sources.Add(source);
                SetDirectBake(source, true);
            }
            link.BakedDirectLights = sources.ToArray();
            Debug.Log("Live Link applied " + link.BakedPage.name + " to " + go.name +
                " at lightmap index " + go.GetComponent<MeshRenderer>().lightmapIndex + ".", go);
            EditorUtility.SetDirty(link);
            PrefabUtility.RecordPrefabInstancePropertyModifications(link);
            MeshSceneChanged(go);
        }

        // A linked Mesh asset is updated in place. A scene opened later can therefore reference
        // the same asset GUID with entirely different vertices or lightmap charts.
        static string GeometrySignature(Mesh mesh)
        {
            using (var hash = SHA256.Create())
            using (var stream = new CryptoStream(Stream.Null, hash, CryptoStreamMode.Write))
            using (var buffered = new BufferedStream(stream, 65536))
            using (var writer = new BinaryWriter(buffered))
            {
                writer.Write(mesh.vertexCount);
                foreach (var p in mesh.vertices) { writer.Write(p.x); writer.Write(p.y); writer.Write(p.z); }
                foreach (var uv in mesh.uv2) { writer.Write(uv.x); writer.Write(uv.y); }
                writer.Write(mesh.subMeshCount);
                for (int i = 0; i < mesh.subMeshCount; i++)
                {
                    var triangles = mesh.GetTriangles(i);
                    writer.Write(triangles.Length);
                    foreach (int index in triangles) writer.Write(index);
                }
                writer.Flush();
                stream.FlushFinalBlock();
                return Convert.ToBase64String(hash.Hash);
            }
        }

        static bool CanInstall(GameObject go, Texture2D page, bool restoring)
        {
            var renderer = go.GetComponent<MeshRenderer>();
            if (!renderer || !page || Lightmapping.isRunning) return false;
            TrimBeforeReplacement(go.scene);
            var maps = LightmapSettings.lightmaps;
            // Do not displace a Unity bake or reinterpret another scene's directional slots.
            int current = renderer.lightmapIndex;
            var link = go.GetComponent<BlendityLink>();
            var expected = restoring ? page : link ? link.BakedPage : null;
            if (renderer.lightmapScaleOffset != new Vector4(1, 1, 0, 0) ||
                ((uint)current < maps.Length && (!expected || maps[current]?.lightmapColor != expected ||
                maps[current].lightmapDir || maps[current].shadowMask)))
            {
                string assigned = (uint)current < maps.Length && maps[current]?.lightmapColor
                    ? maps[current].lightmapColor.name : "no color page";
                Debug.LogWarning("Live Link kept Unity's lightmap assignment on " + go.name +
                    " (index " + current + ", " + assigned + ", scale/offset " + renderer.lightmapScaleOffset +
                    "). Did not apply " + page.name + ". To use the imported map choose " + NativeBake.ImportMenu + ".", go);
                return false;
            }
            if (maps.Length != 0 && LightmapSettings.lightmapsMode != LightmapsMode.NonDirectional)
            {
                Debug.LogWarning("Live Link kept Unity's directional lighting. To use the imported map choose " +
                    NativeBake.ImportMenu + ".", go);
                return false;
            }
            return maps.Length < 65534 || Array.Exists(maps, m => m != null && m.lightmapColor == page && !m.lightmapDir && !m.shadowMask);
        }

        static bool Install(GameObject go, Texture2D page)
        {
            if (!CanInstall(go, page, true)) return false;
            var renderer = go.GetComponent<MeshRenderer>();
            var maps = LightmapSettings.lightmaps;
            int slot = Array.FindIndex(maps, m => m != null && m.lightmapColor == page && !m.lightmapDir && !m.shadowMask);
            if (slot < 0)
            {
                if (maps.Length >= 65534) return false;
                slot = maps.Length;
                Array.Resize(ref maps, slot + 1);
                maps[slot] = new LightmapData { lightmapColor = page };
                if (slot == 0) LightmapSettings.lightmapsMode = LightmapsMode.NonDirectional;
                LightmapSettings.lightmaps = maps;
                appended[slot] = page;
            }
            renderer.lightmapScaleOffset = new Vector4(1, 1, 0, 0);
            renderer.lightmapIndex = slot;
            return true;
        }

        // Unity tears down its LightmapSettings manager between closing and replacing
        // scenes. Even querying Lightmapping.isRunning in sceneClosed can abort the editor.
        static readonly HashSet<Scene> pendingLighting = new HashSet<Scene>();
        static bool lightingQueued, trimPending, activationPending, restoreLoaded, sceneTransition;

        static void QueueLighting(bool trim = false, bool activation = false)
        {
            trimPending |= trim;
            activationPending |= activation;
            if (lightingQueued) return;
            lightingQueued = true;
            EditorApplication.delayCall += FlushLighting;
        }

        static void ResetLightingOwnership()
        {
            appended.Clear();
            pendingLighting.Clear();
            trimPending = activationPending = restoreLoaded = false;
        }

        // Live delivery can clear and replace a page in a single message. Waiting
        // until after append would strand the old tail inside the atlas. Only
        // drain an ordinary ClearPage request, never a pending scene transition.
        static void TrimBeforeReplacement(Scene scene)
        {
            if (!trimPending || sceneTransition || restoreLoaded || activationPending ||
                pendingLighting.Count != 0 || !scene.IsValid() || !scene.isLoaded ||
                scene != SceneManager.GetActiveScene() || EditorApplication.isPlayingOrWillChangePlaymode ||
                EditorApplication.isCompiling || EditorApplication.isUpdating ||
                PrefabStageUtility.GetCurrentPrefabStage() != null || Lightmapping.isRunning ||
                Lightmapping.lightingDataAsset) return;
            trimPending = false;
            TrimUnusedPages();
        }

        [InitializeOnLoadMethod]
        static void WatchBakedScenes()
        {
            EditorSceneManager.sceneClosed += scene =>
            {
                sceneTransition = true;
                pendingLighting.Remove(scene);
                QueueLighting(trim: true);
            };
            EditorSceneManager.newSceneCreated += (scene, setup, mode) =>
            {
                if (mode == NewSceneMode.Single) ResetLightingOwnership();
            };
            EditorSceneManager.sceneOpened += (scene, mode) =>
            {
                if (mode == OpenSceneMode.Single) ResetLightingOwnership();
                pendingLighting.Add(scene);
                QueueLighting(activation: true);
            };
            EditorSceneManager.activeSceneChangedInEditMode += (previous, active) =>
                QueueLighting(activation: true);
            restoreLoaded = true;
            QueueLighting();
        }

        static void FlushLighting()
        {
            lightingQueued = false;
            if (!restoreLoaded && pendingLighting.Count == 0 &&
                (appended.Count == 0 || (!trimPending && !activationPending)))
            {
                sceneTransition = trimPending = activationPending = false;
                return;
            }
            if (EditorApplication.isPlayingOrWillChangePlaymode || EditorApplication.isCompiling ||
                EditorApplication.isUpdating || SceneManager.sceneCount == 0)
            {
                QueueLighting();
                return;
            }
            var active = SceneManager.GetActiveScene();
            if (!active.IsValid() || !active.isLoaded || PrefabStageUtility.GetCurrentPrefabStage() != null ||
                Lightmapping.isRunning)
            {
                QueueLighting();
                return;
            }
            if (restoreLoaded)
                for (int i = 0; i < SceneManager.sceneCount; i++)
                    pendingLighting.Add(SceneManager.GetSceneAt(i));
            var scenes = new List<Scene>(pendingLighting);
            pendingLighting.Clear();
            sceneTransition = false;
            bool trim = trimPending, activation = activationPending;
            trimPending = activationPending = restoreLoaded = false;

            // A native bake supersedes any previous bridge claims on the global array.
            if (Lightmapping.lightingDataAsset)
            {
                appended.Clear();
                return;
            }
            // A close, additive reopen and activation can all arrive in one editor tick.
            // Release stale tails first, then correct only a fully owned color atlas.
            if (trim && appended.Count != 0) TrimUnusedPages();
            if (activation && appended.Count != 0) RepairOwnedMode();
            foreach (var scene in scenes) RestorePages(scene);
        }

        static void RepairOwnedMode()
        {
            if (LightmapSettings.lightmapsMode == LightmapsMode.NonDirectional) return;
            var maps = LightmapSettings.lightmaps;
            if (maps.Length == 0) return;
            for (int i = 0; i < maps.Length; i++)
            {
                var map = maps[i];
                if (!appended.TryGetValue(i, out var page) || !page || map == null ||
                    map.lightmapColor != page || map.lightmapDir || map.shadowMask) return;
            }
            LightmapSettings.lightmapsMode = LightmapsMode.NonDirectional;
        }

        static void RestorePages(Scene scene)
        {
            if (!scene.IsValid() || !scene.isLoaded) return;
            var active = new HashSet<BlendityLink>();
            var lamps = new List<BlendityLink>();
            foreach (var rootObject in scene.GetRootGameObjects())
                foreach (var link in rootObject.GetComponentsInChildren<BlendityLink>(true))
                {
                    if (link.Kind == "light") lamps.Add(link);
                    if (!link.BakedPage) continue;
                    var filter = link.GetComponent<MeshFilter>();
                    if (link.BakedMesh && link.BakedTransform == link.transform.localToWorldMatrix &&
                        filter && filter.sharedMesh == link.BakedMesh && link.BakedMesh.isReadable &&
                        link.BakedMesh.HasVertexAttribute(UnityEngine.Rendering.VertexAttribute.TexCoord1) &&
                        link.BakedGeometry == GeometrySignature(link.BakedMesh) &&
                        SupportsSavedDirect(link.BakedDirectLights) && Install(link.gameObject, link.BakedPage))
                        active.UnionWith(link.BakedDirectLights);
                    else DetachSlot(link);
                }
            foreach (var lamp in lamps) SetDirectBake(lamp, active.Contains(lamp));
        }
    }
}
