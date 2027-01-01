// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.Collections.Generic;
using UnityEditor;
using UnityEngine;
using Json = System.Collections.Generic.Dictionary<string, object>;

namespace Blendity.LiveLink
{
    public sealed partial class LiveLinkApplier
    {
        // One active Scene view overlay. Never replace a serialized filter, collider or material with a preview.
        Mesh previewGeometry;
        Texture2D previewPixels;
        Material[] previewMaterials;
        GameObject previewObject126;
        long previewId;

        void ClearPreview()
        {
            if (previewMaterials == null) return;
            SceneView.duringSceneGui -= DrawPreview;
            foreach (var mat in previewMaterials)
                if (mat) UnityEngine.Object.DestroyImmediate(mat);
            if (previewPixels) UnityEngine.Object.DestroyImmediate(previewPixels);
            if (previewGeometry) UnityEngine.Object.DestroyImmediate(previewGeometry);
            previewObject126 = null;
            previewMaterials = null;
            previewId = 0;
            SceneView.RepaintAll();
        }

        void DrawPreview(SceneView view)
        {
            if (Event.current.type != EventType.Repaint || !previewObject126 || !previewObject126.activeInHierarchy ||
                !root || !previewObject126.transform.IsChildOf(root) || previewObject126.GetComponent<BlendityLink>()?.Id != previewId)
                return;
            var mesh = previewGeometry ? previewGeometry : OwnMesh(previewObject126);
            if (!mesh) return;
            for (int i = 0; i < previewMaterials.Length && i < mesh.subMeshCount; ++i)
                if (previewMaterials[i] && previewMaterials[i].SetPass(0))
                    Graphics.DrawMeshNow(mesh, previewObject126.transform.localToWorldMatrix, i);
        }

        void Preview(long id, GlbMesh geometry, Texture2D pixels, int mapKey, string channel)
        {
            if (previewGeometry && pixels) { UnityEngine.Object.DestroyImmediate(pixels); return; }
            ClearPreview();
            previewObject126 = Objects[id];
            previewId = id;
            previewPixels = pixels;
            previewMaterials = new Material[geometry.Slots.Count];
            try
            {
                if (!pixels)
                {
                    previewGeometry = BuildMesh(geometry, "Blendity preview");
                    previewGeometry.hideFlags = HideFlags.HideAndDontSave;
                }
                for (int i = 0; i < geometry.Slots.Count; ++i)
                {
                    int slot = geometry.Slots[i];
                    if (!slots.TryGetValue(id, out var keys) || slot < 0 || slot >= keys.Length) continue;
                    int key = keys[slot];
                    if (pixels && key != mapKey) continue;
                    if (!translated1093.TryGetValue(key, out var source)) materials.TryGetValue(key, out source);
                    if (!source) continue;
                    var mat = previewMaterials[i] = new Material(source) { hideFlags = HideFlags.HideAndDontSave };
                    if (!pixels) continue;
                    if (channel == "Base Map") mat.mainTexture = pixels;
                    else if (channel == "Emission Map" && mat.HasProperty("_EmissionMap"))
                        mat.SetTexture("_EmissionMap", pixels);
                    else if (channel == "Normal Map" && mat.HasProperty("_BumpMap"))
                        mat.SetTexture("_BumpMap", pixels);
                }
                SceneView.duringSceneGui += DrawPreview;
                SceneView.RepaintAll();
            }
            catch { ClearPreview(); throw; }
        }

        GlbMesh ValidateDelivery(long id, LiveLinkMessage m)
        {
            var go = Objects[id];
            if (!go.GetComponent<MeshFilter>() || !go.GetComponent<MeshRenderer>() || m.Json.ContainsKey("skin") ||
                m.Json.ContainsKey("lightmap") || m.Json.ContainsKey("shapes") || m.Bin == null)
                throw new FormatException("Expected a static mesh delivery.");
            CheckProjectMaterials(go);
            if (appliedMeshes.ContainsKey(id) || OwnMesh(go))
            {
                long source = MeshSource(m.Json, id);
                if (source == id)
                {
                    var target = go.GetComponent<BlendityLink>();
                    if (!target.Borrows(0) && !target.FrozenMesh(0))
                    {
                        // Only a complete normal final can enter StoreMesh's recovery path.
                        if (OwnMesh(go) || m.Json.ContainsKey("history127") ||
                            m.Json.GetDict("revision126")?.GetString("op") != "final" ||
                            string.IsNullOrEmpty(target.MeshAssetGuid(0))) TargetMesh(id, out _);
                    }
                    else if (!m.Json.ContainsKey("meshSource") || !OwnMesh(go) ||
                        (target.FrozenMesh(0) ? OwnMesh(go) != target.FrozenMesh(0) :
                         !target.FollowsMesh(0, AssetDatabase.AssetPathToGUID(AssetDatabase.GetAssetPath(OwnMesh(go))))))
                        throw new FormatException("Replaced managed mesh.");
                }
                else
                {
                    var link = go.GetComponent<BlendityLink>();
                    var current = OwnMesh(go);
                    if (!current || !participants.Contains(source) || Deleted(source) || Unlinked(source) ||
                        !Objects.TryGetValue(source, out var owner) || !owner ||
                        (current != link.FrozenMesh(0) && !VerifiedBorrow(link, 0, current)))
                        throw new FormatException("Replaced mesh instance.");
                }
            }
            var geometry = GlbReader.ReadMesh(m.Bin);
            if (geometry.Joints != null || geometry.Targets.Count != 0 || geometry.VertexCount == 0)
                throw new FormatException("Invalid preview geometry.");
            slots.TryGetValue(id, out var keys);
            foreach (int slot in geometry.Slots)
                if (slot < 0 || slot >= Math.Max(1, keys?.Length ?? 0)) throw new FormatException("Unknown material slot.");
            return geometry;
        }

        void DeliverMesh(long id, LiveLinkMessage m, string op, bool prepare = false, GlbMesh checkedMesh = null)
        {
            if (op == "cancel") { if (previewId == id) ClearPreview(); return; }
            var geometry = checkedMesh ?? ValidateDelivery(id, m);
            if (prepare) return;
            if (op == "preview") Preview(id, geometry, null, 0, "");
            else
            {
                if (previewId == id) ClearPreview();
                OnMesh(m.Json, m.Bin, geometry);
            }
        }

        void DeliverMap(long id, LiveLinkMessage m, Json revision)
        {
            int texture = SurfaceBytes.Integer(m.Json.GetNumber("key"), 1, int.MaxValue);
            string channel = null;
            int material = 0;
            // The same session key can occur in multiple maps. Require one live route.
            foreach (var owner in slots)
            {
                if (!Objects.TryGetValue(owner.Key, out var go) || !go || Deleted(owner.Key)) continue;
                foreach (int key in new HashSet<int>(owner.Value))
                {
                    if (!materialMsgs.TryGetValue(key, out var msg)) continue;
                    var maps = msg.GetDict("maps");
                    if (maps == null) continue;
                    foreach (var pair in maps)
                    {
                        if (!(pair.Value is Json entry) || entry.GetNumber("texture") != texture) continue;
                        string token = msg.GetString("material126");
                        if (channel != null || owner.Key != id || !SyncScope.Token(token) ||
                            revision.GetString("asset") != "material_" + token ||
                            revision.GetString("component") != "map_" + token.Length + "_" + token + "_" + pair.Key.Replace(' ', '_') ||
                            entry.GetBool("non_color") != m.Json.GetBool("non_color"))
                            throw new FormatException("Ambiguous or stale texture binding.");
                        channel = pair.Key;
                        material = key;
                    }
                }
            }
            CheckProjectMaterials(Objects[id]);
            if (channel == null) throw new FormatException("Texture has no active material binding.");
            if (revision.GetString("op") == "cancel") { if (previewId == id) ClearPreview(); return; }
            if (m.Json.GetString("format") != "png" || m.Bin == null || m.Bin.Length < 24 ||
                m.Bin[0] != 137 || m.Bin[1] != 80 || m.Bin[2] != 78 || m.Bin[3] != 71)
                throw new FormatException("Expected a PNG texture.");
            string mode = m.Json.GetString("import_mode", "");
            if (m.Json.ContainsKey("import_mode") && (revision.GetString("op") != "final" ||
                (mode != "automatic" && mode != "enforce" && mode != "export_only")))
                throw new FormatException("Invalid texture import mode.");
            var staged = new Texture2D(2, 2, TextureFormat.RGBA32, true, m.Json.GetBool("non_color"));
            try
            {
                if (!staged.LoadImage(m.Bin) || staged.width != m.Json.GetNumber("width") ||
                    staged.height != m.Json.GetNumber("height")) throw new FormatException("Invalid texture dimensions.");
                if (revision.GetString("op") == "preview")
                {
                    if (!meshes.TryGetValue(id, out var geometry)) return;
                    staged.hideFlags = HideFlags.HideAndDontSave;
                    Preview(id, geometry, staged, material, channel);
                    staged = null;
                    return;
                }
                if (previewId == id && previewPixels) ClearPreview();
                if (mode == "export_only") return; // finally releases the decoded copy
                staged.name = m.Json.GetString("name", "Texture");
                // All paired maps start with Unity's sampler defaults. Carry the actual
                // sampler across replacement unless the artist requests a fresh import.
                if (mode != "enforce" && texByKey.TryGetValue(texture, out var prior) && prior)
                {
                    var sampler = AppliedMaterial(id, material)
                        ? profiles1093.SamplerSource(material, channel, prior) : prior;
                    staged.filterMode = sampler.filterMode;
                    staged.wrapModeU = sampler.wrapModeU;
                    staged.wrapModeV = sampler.wrapModeV;
                    staged.anisoLevel = sampler.anisoLevel;
                    staged.mipMapBias = sampler.mipMapBias;
                }
                texByKey[texture] = staged;
                staged = null;
                OnMaterial(materialMsgs[material]);
            }
            finally { if (staged) UnityEngine.Object.DestroyImmediate(staged); }
        }
    }
}
