// SPDX-License-Identifier: GPL-2.0-or-later
// Session-scoped resource handles. Transport has already validated offsets, length and CRC.
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Runtime.CompilerServices;
using UnityEditor;
using UnityEngine;
using Json = System.Collections.Generic.Dictionary<string, object>;
using UObj = UnityEngine.Object;

namespace Blendity.LiveLink
{
    public sealed partial class LiveLinkApplier
    {
        sealed class Resource
        {
            public byte[] Bytes;
            public GlbMesh Geometry;
            public Json Template;
            public Texture2D Image;
        }

        sealed class Assignment
        {
            public string[] Ids, Keys;
        }

        Dictionary<string, Resource> resources = new Dictionary<string, Resource>();
        Dictionary<long, Assignment> assignments = new Dictionary<long, Assignment>();
        Dictionary<string, Material> instances = new Dictionary<string, Material>();
        ulong assetRevision, atlasRevision;
        string atlasContent;
        readonly Dictionary<long, Texture2D> installed = new Dictionary<long, Texture2D>();
        bool undoWatching, bulkDetached;

        // Unity broadcasts the group revert to every watcher. A retained local
        // material can differ from the imported slots without any operator Undo.
        static int bulkRollbackDepth;

        // Renderer.lightmapIndex is runtime state. Unity restores the serialized link on
        // Undo but leaves the renderer pointing at the last submitted page.
        void WatchBulkUndo()
        {
            if (undoWatching) return;
            undoWatching = true;
            var weak = new WeakReference<LiveLinkApplier>(this);
            void Restore()
            {
                if (!weak.TryGetTarget(out var owner) || !owner.root)
                {
                    Undo.undoRedoPerformed -= Restore;
                    return;
                }
                if (bulkRollbackDepth == 0) owner.ReconcileUndo();
            }
            Undo.undoRedoPerformed += Restore;
        }

        void ReconcileUndo()
        {
            bool changed = false;
            foreach (var id in installed.Keys.ToArray())
            {
                if (!Objects.TryGetValue(id, out var go) || !go) continue;
                var link = go.GetComponent<BlendityLink>();
                var renderer = go.GetComponent<MeshRenderer>();
                if (!link || !renderer) continue;
                if (link.BakedPage == installed[id])
                {
                    if (charts.TryGetValue(id, out var chart) &&
                        (!link.BakedMesh || OwnMesh(go) != link.BakedMesh || GeometrySignature(link.BakedMesh) != chart.Signature ||
                         !SupportsSavedDirect(link.BakedDirectLights))) changed = true;
                    continue;
                }
                changed = true;
                var maps = LightmapSettings.lightmaps;
                int slot = renderer.lightmapIndex;
                if ((uint)slot < maps.Length && maps[slot]?.lightmapColor == installed[id] &&
                    installed[id] && !maps[slot].lightmapDir && !maps[slot].shadowMask)
                    renderer.lightmapIndex = -1;
                if (link.BakedPage && link.BakedMesh && OwnMesh(go) == link.BakedMesh &&
                    link.BakedGeometry == GeometrySignature(link.BakedMesh))
                    Install(go, link.BakedPage);
                installed[id] = link.BakedPage;
            }
            foreach (long id in assignments.Keys)
                if (Objects.TryGetValue(id, out var go) && go && go.TryGetComponent<MeshRenderer>(out var renderer) &&
                    importedSlots.TryGetValue(renderer, out var known) && !known.SequenceEqual(renderer.sharedMaterials))
                    changed = true;
            if (!changed) return;
            lightUsers.Clear();
            foreach (var go in Objects.Values)
            {
                var link = go ? go.GetComponent<BlendityLink>() : null;
                if (!link || !link.BakedPage || link.BakedDirectLights == null) continue;
                foreach (var lamp in link.BakedDirectLights)
                    if (lamp) lightUsers[lamp] = lightUsers.TryGetValue(lamp, out int n) ? n + 1 : 1;
            }
            bulkDetached = true;
            receiver.Report = "Undo changed linked resources. Reconnect before importing more bulk updates.";
        }

        // A full sync invalidates handles and staging even if the socket is unchanged.
        void ResetBulk(bool newBinding = true)
        {
            installed.Clear();
            bulkDetached = false;
            resources.Clear();
            assignments.Clear();
            instances.Clear();
            charts.Clear();
            bulkPages.Clear();
            atlasContent = null;
            if (newBinding) assetRevision = atlasRevision = 0;
        }

        readonly Dictionary<Renderer, Material[]> importedSlots = new Dictionary<Renderer, Material[]>();
        // URP can change the dirty count on an untouched Lit material. Editor JSON
        // records properties and keywords but can omit transient texture references.
        sealed class MaterialStamp
        {
            readonly string state;
            readonly int[] properties;
            readonly Texture[] textures;

            public MaterialStamp(Material material)
            {
                state = EditorJsonUtility.ToJson(material);
                properties = material.GetTexturePropertyNameIDs();
                // Unity can return a null-like wrapper for an unused shader slot.
                // Keep genuine references so destroying a previously assigned map still counts as an edit.
                textures = properties.Select(id =>
                {
                    var texture = material.GetTexture(id);
                    return texture ? texture : null;
                }).ToArray();
            }

            public bool Matches(Material material)
            {
                if (string.IsNullOrEmpty(state) || state != EditorJsonUtility.ToJson(material)) return false;
                for (int i = 0; i < properties.Length; i++)
                {
                    var original = textures[i];
                    if ((!ReferenceEquals(original, null) && !original) ||
                        original != material.GetTexture(properties[i])) return false;
                }
                return true;
            }
        }

        readonly ConditionalWeakTable<Material, MaterialStamp> materialStamps = new ConditionalWeakTable<Material, MaterialStamp>();

        void RememberSlots(Renderer renderer, Material[] materials)
        {
            importedSlots[renderer] = materials;
            foreach (var mat in materials)
                if (mat && owned1093.TryGetValue(mat, out _))
                    materialStamps.GetValue(mat, m => new MaterialStamp(m));
        }

        static void RequireBulk(bool ok, string reason)
        {
            if (!ok) throw new FormatException(reason);
        }

        static ulong BulkId(object raw)
        {
            string value = raw as string;
            if (!ulong.TryParse(value, out var id) || id == 0 || id.ToString() != value)
                throw new FormatException("Invalid resource identifier");
            return id;
        }

        static List<object> Items(Json j, string key)
        {
            return j.Get(key) as List<object> ?? throw new FormatException("Missing " + key);
        }

        static int Whole(object value, int max)
        {
            if (!(value is double n) || !(n >= 0 && n <= max && (int)n == n))
                throw new FormatException("Expected bounded integer");
            return (int)n;
        }

        bool ApplyBulk(LiveLinkMessage m)
        {
            int undo = -1;
            try
            {
                RequireBulk(!bulkDetached, "Reconnect after Undo");
                RequireBulk(m.VerifiedTransfer && !Playing && !EditorApplication.isPlayingOrWillChangePlaymode &&
                    !Lightmapping.isRunning && m.Json.GetNumber("version") == 1, "Unavailable transfer");
                ulong revision = BulkId(m.Json.Get("revision"));
                Json body = m.Json.GetDict("body") ?? throw new FormatException("Missing bulk body");
                bool atlas = m.Type == "ll125_atlas";
                if (atlas) RequireBulk(m.Json.GetString("owner") == "0", "Invalid atlas owner");
                string content = atlas && body.ContainsKey("bake127") ? body.GetString("bake127") : null;
                bool replay = atlas && revision == atlasRevision && atlasContent != null && content == atlasContent;
                RequireBulk(replay || revision > (atlas ? atlasRevision : assetRevision), "Stale revision");
                if (replay)
                {
                    ImportAtlas(body, m.Bin, true);
                    receiver.Report = "";
                    return true;
                }
                Undo.IncrementCurrentGroup();
                undo = Undo.GetCurrentGroup();
                Undo.SetCurrentGroupName(atlas ? "Import Blendity lighting" : "Import Blendity assets");
                if (atlas)
                {
                    ImportAtlas(body, m.Bin);
                }
                else
                {
                    RequireBulk(m.Bin.Length == 0, "Unexpected asset attachment");
                    ImportAssets(checked((long)BulkId(m.Json.Get("owner"))), body);
                    assetRevision = revision;
                }
                WatchBulkUndo();
                Undo.CollapseUndoOperations(undo);
                Undo.IncrementCurrentGroup();
                if (atlas)
                {
                    atlasRevision = revision;
                    atlasContent = content;
                }
                receiver.Report = "";
                return true;
            }
            catch (Exception ex)
            {
                if (undo >= 0)
                {
                    ++bulkRollbackDepth;
                    try { Undo.RevertAllDownToGroup(undo); }
                    finally { --bulkRollbackDepth; }
                }
                receiver.Report = "Rejected transfer. " + ex.Message;
                return false;
            }
        }

        // Validate ownership before either route touches a linked native asset.
        Mesh TargetMesh(long id, out GameObject go)
        {
            RequireBulk(Objects.TryGetValue(id, out go) && go && go.scene == root.gameObject.scene &&
                go.transform.IsChildOf(root) && go.GetComponent<MeshRenderer>() &&
                go.GetComponent<BlendityLink>()?.Id == id, "Missing static owner");
            var mesh = OwnMesh(go);
            RequireBulk(mesh && mesh.isReadable && appliedMeshes.TryGetValue(id, out var owned) &&
                mesh == owned && mesh.blendShapeCount == 0 && meshes.ContainsKey(id) &&
                AssetDatabase.AssetPathToGUID(AssetDatabase.GetAssetPath(mesh)) ==
                go.GetComponent<BlendityLink>().MeshAssetGuid(0), "Replaced mesh");
            return mesh;
        }

        static Resource DecodeResource(Json item, List<UObj> staged)
        {
            string hex = item.GetString("hex");
            RequireBulk(hex.Length > 0 && hex.Length <= 57344 && hex.Length % 2 == 0, "Invalid asset size");
            var bytes = new byte[hex.Length / 2];
            const string digits = "0123456789abcdef";
            for (int i = 0; i < bytes.Length; i++)
            {
                int hi = digits.IndexOf(hex[2 * i]), lo = digits.IndexOf(hex[2 * i + 1]);
                RequireBulk(hi >= 0 && lo >= 0, "Invalid hex");
                bytes[i] = (byte)(hi * 16 + lo);
            }
            var asset = new Resource { Bytes = bytes };
            switch (item.GetString("kind"))
            {
                case "geometry":
                    asset.Geometry = GlbReader.ReadMesh(bytes);
                    break;
                case "material":
                    asset.Template = MiniJson.Parse(new UTF8Encoding(false, true).GetString(bytes), true, true) as Json
                        ?? throw new FormatException("Invalid template");
                    break;
                case "texture":
                    int start = Array.IndexOf(bytes, (byte)10) + 1;
                    RequireBulk(start > 1 && start < 32, "Invalid RGBA header");
                    var header = Encoding.ASCII.GetString(bytes, 0, start - 1).Split(' ');
                    int w = int.Parse(header[0]), h = int.Parse(header[1]);
                    RequireBulk(header.Length == 3 && (header[2] == "0" || header[2] == "1") &&
                        w > 0 && h > 0 && w <= 4096 && h <= 4096 && bytes.Length - start == w * h * 4, "Invalid RGBA size");
                    var image = new Texture2D(w, h, TextureFormat.RGBA32, false, header[2] == "0");
                    staged.Add(image);
                    image.LoadRawTextureData(bytes.Skip(start).ToArray());
                    image.Apply(false, false);
                    asset.Image = image;
                    break;
                default: throw new FormatException("Unsupported resource kind");
            }
            return asset;
        }

        Material BulkMaterial(string key, Dictionary<string, Resource> cache, List<UObj> staged)
        {
            var ids = key.Split('/');
            var template = cache[ids[0]].Template;
            var surface = template.GetDict("ll125_surface");
            var channels = Items(template, "channels");
            var maps = Items(surface, "maps");
            RequireBulk(channels.Count + 1 == ids.Length && surface.GetNumber("version") == 1, "Channel layout");
            var color = Vector1093(surface, "base", true, 1, 1, 1);
            var glow = Vector1093(surface, "emission", true, 0, 0, 0);
            var input = new SurfaceProfiles.Input {
                Pipeline = Pipeline, Alpha = new[] { "OPAQUE", "MASK", "BLEND" }[Whole(surface.Get("alpha"), 2)],
                Base = new Color(color[0], color[1], color[2], Factor1093(surface, "opacity", 1)),
                Emission = new Color(glow[0], glow[1], glow[2]) * Factor1093(surface, "emission_strength", 1, 65504),
                Metallic = Factor1093(surface, "metallic", 0), Roughness = Factor1093(surface, "roughness", .5f),
                DoubleSided = Flag1093(surface, "double_sided"), Cutoff = Factor1093(surface, "cutoff", .5f)
            };
            int previous = -1;
            for (int i = 0; i < channels.Count; ++i)
            {
                int ch = Whole(channels[i], 12);
                var spec = (Json)maps[ch];
                var image = cache[ids[i + 1]].Image;
                RequireBulk(ch > previous && image && spec.GetNumber("uv") == 0 && spec.GetNumber("radians") == 0 &&
                    spec.GetBool("srgb") == image.isDataSRGB, "Unsupported channel mapping");
                previous = ch;
                var scale = Vector1093(spec, "scale", false, 1, 1);
                var offset = Vector1093(spec, "offset", false, 0, 0);
                var st = new Vector2(scale[0], scale[1]);
                var shift = new Vector2(offset[0], offset[1]);
                RequireBulk(i == 0 || (input.Scale == st && input.Offset == shift), "Independent UV transforms");
                input.Scale = st;
                input.Offset = shift;
                var map = new SurfaceProfiles.Map { Texture = image, Component = Whole(spec.Get("component"), 3),
                    Flip = spec.GetBool("flip_green"), Revision = image.updateCount };
                switch (ch)
                {
                    case 0: input.ColorMap = map; break;
                    case 1: input.Glow = map; break;
                    case 3: input.Normal = map; break;
                    case 5: input.Metal = map; break;
                    case 6: input.Rough = map; break;
                    case 7: input.AO = map; break;
                    case 8: input.Opacity = map; break;
                    default: throw new FormatException("Unsupported texture channel");
                }
            }
            var profiles = new SurfaceProfiles();
            if (!profiles.TryGet(1, input, null, out var result, out string report, staged)) throw new FormatException(report);
            return result;
        }

        void ImportAssets(long owner, Json body)
        {
            var staged = new List<UObj>();
            try { CommitAssets(owner, body, staged); }
            catch
            {
                foreach (var item in staged) if (item && !EditorUtility.IsPersistent(item)) UObj.DestroyImmediate(item);
                throw;
            }
        }

        static bool MatchingMesh(Mesh current, GlbMesh source)
        {
            if (source == null || current.vertexCount != source.VertexCount ||
                current.subMeshCount != source.Submeshes.Count || current.colors32.Length != 0 ||
                !current.vertices.SequenceEqual(ToVectors(source.Positions)) ||
                !current.normals.SequenceEqual(ToVectors(source.Normals))) return false;
            var uv = current.uv;
            if (uv.Length != source.VertexCount) return false;
            for (int i = 0; i < uv.Length; i++)
                if (uv[i].x != source.Uvs[2*i] || uv[i].y != source.Uvs[2*i+1]) return false;
            for (int i = 0; i < current.subMeshCount; i++)
                if (!current.GetTriangles(i).SequenceEqual(source.Submeshes[i])) return false;
            return true;
        }

        void CommitAssets(long owner, Json body, List<UObj> staged)
        {
            var cache = new Dictionary<string, Resource>(resources);
            var next = new Dictionary<long, Assignment>(assignments);
            var materialsByKey = new Dictionary<string, Material>(instances);
            var ids = Items(body, "ids").Cast<string>().ToArray();
            var keys = Items(body, "material_keys").Cast<string>().ToArray();
            RequireBulk(body.Get("remove") is bool && ids.Length <= 113 && keys.Length <= 8, "Invalid asset assignment");
            foreach (Json item in Items(body, "create"))
            {
                string id = BulkId(item.Get("id")).ToString();
                RequireBulk(ids.Contains(id) && !cache.ContainsKey(id), "Duplicate or unused asset");
                cache.Add(id, DecodeResource(item, staged));
            }
            if (body.GetBool("remove"))
            {
                RequireBulk(ids.Length == 0 && keys.Length == 0, "Invalid removal");
                next.Remove(owner);
            }
            else
            {
                RequireBulk(keys.Length > 0 && ids.Length > 1 && ids.Skip(1).SequenceEqual(keys.SelectMany(k => k.Split('/'))),
                    "Material handle mismatch");
                next[owner] = new Assignment { Ids = ids, Keys = keys };
            }
            var live = new HashSet<string>(next.Values.SelectMany(a => a.Ids));
            foreach (string id in Items(body, "retire"))
                RequireBulk(!live.Contains(id) && cache.Remove(id), "Retired referenced resource");
            RequireBulk(cache.Count == live.Count && cache.Values.Sum(x => (long)x.Bytes.Length) <= 67108864, "Invalid cache delta");
            var active = new HashSet<string>(next.Values.SelectMany(a => a.Keys));
            foreach (var key in instances.Keys) if (!active.Contains(key)) materialsByKey.Remove(key);
            if (ids.Length > 0)
            {
                RequireBulk(Objects.TryGetValue(owner, out var go) && go && go.scene == root.gameObject.scene &&
                    go.transform.IsChildOf(root) && go.TryGetComponent<BlendityLink>(out var ownerLink) &&
                    ownerLink.Id == owner && ownerLink.Kind == "mesh" && go.GetComponent<MeshFilter>() &&
                    go.GetComponent<MeshRenderer>(), "Missing static renderer");
                var filter = go.GetComponent<MeshFilter>();
                bool first = !filter.sharedMesh && !meshes.ContainsKey(owner) &&
                    string.IsNullOrEmpty(go.GetComponent<BlendityLink>().MeshAssetGuid(0));
                var mesh = first ? null : TargetMesh(owner, out go);
                var matrix = go.transform.localToWorldMatrix;
                var world = Items(body, "world");
                RequireBulk(world.Count == 16 && body.Get("triggers") is bool, "Missing placement");
                for (int i = 0; i < 16; ++i)
                    RequireBulk(Math.Abs((double)world[i] - matrix[i]) < .0001, "Stale placement");
                // The asset stream may beat the asynchronous legacy mesh. In that case create
                // the same per-owner native slot. Never replace a local or mismatched mesh.
                var geometry = cache[ids[0]].Geometry;
                RequireBulk(geometry != null && geometry.VertexCount <= 3072 && geometry.Joints == null &&
                    geometry.Targets.Count == 0 && (first || (geometry.Slots.SequenceEqual(meshes[owner].Slots) &&
                    MatchingMesh(mesh, geometry))), "Await matching static geometry");
                var renderer = go.GetComponent<MeshRenderer>();
                var previous = renderer.sharedMaterials;
                RequireBulk(previous.Length == geometry.Submeshes.Count && importedSlots.TryGetValue(renderer, out var known) &&
                    previous.SequenceEqual(known) && previous.All(m => !m ||
                    (owned1093.TryGetValue(m, out var shader) && shader == m.shader)), "Keeping local material");
                // Repeated immutable handles need no renderer write. Leave the original
                // stamps intact so a later replacement still detects any in-place edits.
                if (!first && assignments.TryGetValue(owner, out var current) &&
                    current.Ids.SequenceEqual(ids) && current.Keys.SequenceEqual(keys) &&
                    geometry.Slots.Select(slot => instances[keys[slot]]).SequenceEqual(previous) &&
                    previous.All(m => m))
                    return;
                foreach (var mat in previous.Distinct())
                    RequireBulk(!mat || (materialStamps.TryGetValue(mat, out var stamp) && stamp.Matches(mat)),
                        "Keeping local material");
                foreach (string key in keys)
                    if (!materialsByKey.ContainsKey(key)) materialsByKey[key] = BulkMaterial(key, cache, staged);
                var result = geometry.Slots.Select(slot => materialsByKey[keys[slot]]).ToArray();
                foreach (var mat in result) owned1093.GetValue(mat, m => m.shader);
                Undo.RegisterCompleteObjectUndo(renderer, "Import Blendity assets");
                if (first)
                {
                    Undo.RegisterCompleteObjectUndo(filter, "Import Blendity geometry");
                    Undo.RegisterCompleteObjectUndo(go.GetComponent<BlendityLink>(), "Import Blendity geometry");
                    filter.sharedMesh = StoreMesh(go, 0, BuildMesh(geometry, go.name));
                    meshes[owner] = geometry;
                    appliedMeshes[owner] = filter.sharedMesh;
                    PrefabUtility.RecordPrefabInstancePropertyModifications(filter);
                }
                renderer.sharedMaterials = result;
                RememberSlots(renderer, result);
                PrefabUtility.RecordPrefabInstancePropertyModifications(renderer);
                MeshSceneChanged(go);
            }
            resources = cache;
            assignments = next;
            instances = materialsByKey;
        }
        sealed class Chart
        {
            public ulong Geometry, Lighting;
            public string Page;
            public Vector2[] UV;
            public string Signature;
        }
        Dictionary<long, Chart> charts = new Dictionary<long, Chart>();
        readonly Dictionary<string, bool> bulkPages = new Dictionary<string, bool>();

        static ulong Placement(Matrix4x4 world)
        {
            unchecked
            {
                ulong h = 0x9E3779B97F4A7C15UL + 0x632BE59BD9B4E019UL;
                for (int i = 0; i < 16; i++)
                {
                    h = (h ^ BitConverter.ToUInt32(BitConverter.GetBytes(world[i]), 0)) * 1099511628211UL;
                    h ^= h >> 29;
                }
                return h == 0 ? 1 : h;
            }
        }

        // TRS reconstruction can change low bits. Only tolerate drift after
        // validating the exact sender matrix against the baked placement.
        static bool MatchesPlacement(Json record, ulong placement, Matrix4x4? current)
        {
            if (!record.ContainsKey("worldBits")) return !current.HasValue || Placement(current.Value) == placement;
            var words = Items(record, "worldBits");
            if (words.Count != 16) return false;
            var source = new Matrix4x4();
            for (int i = 0; i < 16; ++i)
            {
                if (!(words[i] is double word) || !(word >= 0 && word <= uint.MaxValue) ||
                    word != Math.Truncate(word)) return false;
                source[i] = BitConverter.ToSingle(BitConverter.GetBytes((uint)word), 0);
                if (!(Math.Abs(source[i]) <= float.MaxValue) ||
                    (current.HasValue && !(Math.Abs(source[i] - current.Value[i]) <= .00001f))) return false;
            }
            float a = source.determinant, b = current.HasValue ? current.Value.determinant : a;
            return ((a > 0 && b > 0) || (a < 0 && b < 0)) &&
                Math.Abs(a) <= float.MaxValue && Math.Abs(b) <= float.MaxValue &&
                Placement(source) == placement;
        }

        static Dictionary<ulong, byte[]> Records(Json body, string key, BinaryReader input)
        {
            var records = new Dictionary<ulong, byte[]>();
            foreach (Json entry in Items(body, key))
            {
                int size = Whole(entry.Get("size"), 64 << 20);
                RequireBulk(size > 0 && size <= input.BaseStream.Length - input.BaseStream.Position, "Truncated " + key);
                records.Add(BulkId(entry.Get(key == "pages" ? "id" : "owner")), input.ReadBytes(size));
            }
            return records;
        }

        void StagePage(ulong id, byte[] bytes, long[] direct)
        {
            ulong hash = 14695981039346656037UL;
            foreach (byte b in bytes) hash = unchecked((hash ^ b) * 1099511628211UL);
            RequireBulk(hash == id && bytes.Length >= 48 && Encoding.ASCII.GetString(bytes, 0, 4) == "BAP1", "Page identity");
            int w = BitConverter.ToInt32(bytes, 4), h = BitConverter.ToInt32(bytes, 8);
            RequireBulk(w > 0 && h > 0 && w <= 2048 && h <= 2048 && bytes.Length == 48 + w * h * 12 &&
                BitConverter.ToUInt32(bytes, 12) == (direct.Length > 0 ? 4u : 0u), "Unsupported page layout");
            for (int i = 16; i < 48; i++) RequireBulk(bytes[i] == 0, "Unqualified shadow mask");
            for (int i = 48; i < bytes.Length; i += 4)
                RequireBulk(BitConverter.ToSingle(bytes, i) >= 0 && BitConverter.ToSingle(bytes, i) <= float.MaxValue, "Invalid radiance");
            string key = id.ToString();
            var rgb = new byte[bytes.Length - 48];
            Buffer.BlockCopy(bytes, 48, rgb, 0, rgb.Length);
            ReadPage(new Json { ["page"] = key, ["width"] = (double)w, ["height"] = (double)h,
                ["directLights"] = direct.Select(x => (object)(double)x).ToList() }, rgb);
            RequireBulk(pages.ContainsKey(key), "Cannot stage page");
        }

        // Match oriented triangles by source vertex rather than assuming GLB primitive order.
        static Vector2[] ReadCorners(Mesh mesh, GlbMesh source, byte[] bytes, bool mirror,
                                     out (GlbMesh geometry, Vector4[] tangents) expanded)
        {
            expanded = default;
            var indices = mesh.triangles;
            var points = mesh.vertices;
            RequireBulk(indices.Length > 0 && indices.Length <= 300000 && indices.Length * 28 == bytes.Length &&
                points.Length == source.VertexCount, "Corner count mismatch");
            var faces = new Dictionary<(int,int,int), Queue<int>>();
            var uv = new List<Vector2>(new Vector2[points.Length]);
            var split = new Dictionary<(int, Vector2), int>();
            var vertices = new List<Vector3>(points);
            var seen = new bool[points.Length];
            for (int i = 0; i < indices.Length; i += 3)
            {
                var tri = (source.VertexOf[indices[i]], source.VertexOf[indices[i+1]], source.VertexOf[indices[i+2]]);
                if (!faces.TryGetValue(tri, out var list)) faces[tri] = list = new Queue<int>();
                list.Enqueue(i);
            }
            var loops = new Dictionary<uint, int>();
            for (int i = 0; i < bytes.Length; i += 84)
            {
                int A(int corner) => i + 28 * (mirror && corner != 0 ? 3 - corner : corner);
                var key = (BitConverter.ToInt32(bytes,A(0)), BitConverter.ToInt32(bytes,A(1)), BitConverter.ToInt32(bytes,A(2)));
                if (!faces.TryGetValue(key, out var list) || list.Count == 0) throw new FormatException("Triangle mismatch");
                int face = list.Dequeue();
                Vector2 a = default, b = default;
                for (int j = 0; j < 3; ++j)
                {
                    int at = A(j), v = indices[face + j];
                    uint loop = BitConverter.ToUInt32(bytes, at + 4);
                    RequireBulk(!loops.TryGetValue(loop, out int old) || old == source.VertexOf[v], "Loop mismatch");
                    loops[loop] = source.VertexOf[v];
                    float F(int offset) => BitConverter.ToSingle(bytes, at + offset);
                    RequireBulk((points[v] - new Vector3(F(8), F(12), F(16))).sqrMagnitude <= 1e-10f, "Stale corner");
                    var chart = new Vector2(F(20), F(24));
                    RequireBulk(chart.x >= 0 && chart.x <= 1 && chart.y >= 0 && chart.y <= 1, "Invalid UV2");
                    if (!seen[v] || uv[v].Equals(chart))
                    {
                        seen[v] = true;
                        uv[v] = chart;
                    }
                    else
                    {
                        // A GLB vertex can be shared by adjacent UV2 islands. Only
                        // split that vertex, and reuse each exact chart coordinate.
                        if (!split.TryGetValue((v, chart), out int copy))
                        {
                            copy = uv.Count;
                            split.Add((v, chart), copy);
                            uv.Add(chart);
                            vertices.Add(points[v]);
                        }
                        indices[face + j] = copy;
                    }
                    if (j == 0) a = chart;
                    else if (j == 1) b = chart;
                    else RequireBulk(Math.Abs((b.x-a.x)*(chart.y-a.y)-(b.y-a.y)*(chart.x-a.x)) > 0, "Degenerate UV2");
                }
            }
            if (split.Count != 0)
                expanded = SplitAtlasMesh(mesh, source, vertices.ToArray(), indices);
            return uv.ToArray();
        }

        static (GlbMesh geometry, Vector4[] tangents) SplitAtlasMesh(Mesh mesh, GlbMesh source,
                                                                  Vector3[] vertices, int[] indices)
        {
            RequireBulk(source.Joints == null && source.Targets.Count == 0 && MatchingMesh(mesh, source) &&
                mesh.GetVertexAttributes().All(a => a.attribute == UnityEngine.Rendering.VertexAttribute.Position ||
                    a.attribute == UnityEngine.Rendering.VertexAttribute.Normal ||
                    a.attribute == UnityEngine.Rendering.VertexAttribute.Tangent ||
                    a.attribute == UnityEngine.Rendering.VertexAttribute.TexCoord0 ||
                    a.attribute == UnityEngine.Rendering.VertexAttribute.TexCoord1), "Keeping edited mesh channels");
            var expanded = new GlbMesh { Positions = source.Positions, Normals = source.Normals, Uvs = source.Uvs,
                VertexOf = source.VertexOf, NormalGroup = source.NormalGroup };
            expanded.Slots.AddRange(source.Slots);
            expanded.Submeshes.AddRange(source.Submeshes);
            var triangles = new int[source.Submeshes.Count][];
            int offset = 0;
            for (int i = 0; i < triangles.Length; ++i)
            {
                triangles[i] = new int[source.Submeshes[i].Length];
                Array.Copy(indices, offset, triangles[i], 0, triangles[i].Length);
                offset += triangles[i].Length;
            }
            RequireBulk(AlignNativeOrder(expanded, vertices, triangles), "Stale chart topology");
            return (expanded, SplitTangents(mesh, source, indices, vertices.Length));
        }

        // A UV2 seam must not change the normal map's frame. Validate the original
        // material channel and copy by triangle corner, even for coincident positions.
        static Vector4[] SplitTangents(Mesh mesh, GlbMesh source, int[] indices, int count)
        {
            if (!mesh.HasVertexAttribute(UnityEngine.Rendering.VertexAttribute.Tangent)) return null;
            var tangents = mesh.tangents;
            var generated = BuildMesh(source, mesh.name);
            try
            {
                RequireBulk(tangents.Length == mesh.vertexCount && tangents.SequenceEqual(generated.tangents),
                    "Keeping edited mesh tangents");
            }
            finally { UObj.DestroyImmediate(generated); }
            var originals = mesh.triangles;
            var result = new Vector4[count];
            for (int i = 0; i < indices.Length; ++i) result[indices[i]] = tangents[originals[i]];
            return result;
        }

        static string BakeContent(Dictionary<ulong, byte[]> pages, Dictionary<ulong, byte[]> bindings,
                                  Dictionary<ulong, byte[]> corners, ulong[] clears, long[] lights)
        {
            ulong hash = 14695981039346656037UL;
            void Feed(byte value) => hash = unchecked((hash ^ value) * 1099511628211UL);
            void Word(ulong value)
            {
                for (int i = 0; i < 8; ++i) Feed(unchecked((byte)(value >> (8 * i))));
            }
            foreach (var records in new[] { pages, bindings, corners })
            {
                Word((ulong)records.Count);
                foreach (var item in records.OrderBy(p => p.Key))
                {
                    Word(item.Key);
                    Word((ulong)item.Value.Length);
                    if (records != pages)
                        foreach (var value in item.Value) Feed(value);
                    else
                    {
                        ulong page = 14695981039346656037UL;
                        foreach (var value in item.Value) page = unchecked((page ^ value) * 1099511628211UL);
                        RequireBulk(page == item.Key, "Invalid revision page");
                    }
                }
            }
            Word((ulong)clears.Length);
            foreach (var id in clears) Word(id);
            Word((ulong)lights.Length);
            foreach (var id in lights) Word((ulong)id);
            return hash.ToString(System.Globalization.CultureInfo.InvariantCulture);
        }

        void ImportAtlas(Json body, byte[] attachment, bool replay = false)
        {
            var clock = System.Diagnostics.Stopwatch.StartNew();
            using var input = new BinaryReader(new MemoryStream(attachment));
            var incoming = Records(body, "pages", input);
            var changes = Records(body, "bindings", input);
            var records = Items(body, "bindings").Cast<Json>().ToDictionary(r => BulkId(r.Get("owner")));
            var streams = Records(body, "corners", input);
            RequireBulk(input.BaseStream.Position == attachment.Length && streams.Keys.All(changes.ContainsKey), "Atlas framing");
            var direct = Items(body, "directLights").Select(x => checked((long)BulkId(x))).ToArray();
            RequireBulk(direct.Distinct().Count() == direct.Length && CompatiblePipeline(direct.Length != 0), "Unsupported direct lights");
            bool complete = body.ContainsKey("bake127");
            RequireBulk(complete || records.Values.All(r => !r.ContainsKey("worldBits")), "Unexpected placement proof");
            RequireBulk(scope == null || (complete && receiver.Features.ContainsKey("bake127") && seen == null),
                        "Incomplete paired revision");
            if (complete)
            {
                var clears = Items(body, "clears").Select(x => BulkId(x)).ToArray();
                RequireBulk((changes.Count != 0 || (clears.Length != 0 && direct.Length == 0)) &&
                    changes.Count == streams.Count &&
                    BakeContent(incoming, changes, streams, clears, direct) == body.GetString("bake127"),
                    "Incomplete or corrupt bake revision");
                if (replay)
                {
                    // The content ID covers BAB1 but not optional JSON fields.
                    foreach (var item in changes)
                        RequireBulk(item.Value.Length == 56 &&
                            MatchesPlacement(records[item.Key], BitConverter.ToUInt64(item.Value, 20), null),
                            "Invalid replay placement");
                    return;
                }
            }
            bool replace = changes.Count > 0 && OverrideEnabled(root.gameObject.scene);
            var next = new Dictionary<long, Chart>(charts);
            var splits = new Dictionary<long, (GlbMesh geometry, Vector4[] tangents)>();
            var changed = new Dictionary<long, NativeMesh>();
            var touched = new HashSet<long>();
            foreach (var raw in Items(body, "clears"))
            {
                long id = checked((long)BulkId(raw));
                RequireBulk(touched.Add(id), "Duplicate clear");
                if (scope != null && charts.ContainsKey(id))
                    RequireBulk(!Unlinked(id) && !removals.ContainsKey(id), "Unlinked renderer");
                next.Remove(id);
            }
            foreach (var pair in changes)
            {
                long id = checked((long)pair.Key);
                RequireBulk(touched.Add(id) && pair.Value.Length == 56, "Binding conflict");
                if (scope != null)
                    RequireBulk(!Unlinked(id) && !removals.ContainsKey(id) && participants.Contains(id), "Foreign renderer");
                var mesh = TargetMesh(id, out var go);
                var matrix = go.transform.localToWorldMatrix;
                using var r = new BinaryReader(new MemoryStream(pair.Value));
                RequireBulk(r.ReadUInt32() == 0x31424142, "Expected BAB1");
                var page = r.ReadUInt64();
                var geometry = r.ReadUInt64();
                var placement = r.ReadUInt64();
                var lighting = r.ReadUInt64();
                float density = r.ReadSingle();
                RequireBulk(page != 0 && geometry != 0 && lighting != 0 && MatchesPlacement(records[pair.Key], placement, matrix) &&
                    density > 0 && density <= float.MaxValue, "Stale placement or invalid density");
                var scale = new Vector2(r.ReadSingle(), r.ReadSingle());
                var offset = new Vector2(r.ReadSingle(), r.ReadSingle());
                for (int axis = 0; axis < 2; ++axis)
                    RequireBulk(scale[axis] > 0 && offset[axis] >= 0 && scale[axis] <= 1 - offset[axis] &&
                        scale[axis] + offset[axis] > offset[axis], "Invalid atlas rectangle");
                RequireBulk(complete || (scale.Equals(Vector2.one) && offset.Equals(Vector2.zero)),
                    "Legacy atlas requires prepacked UVs");
                Vector2[] uv;
                if (streams.TryGetValue(pair.Key, out var bytes))
                {
                    uv = ReadCorners(mesh, meshes[id], bytes, matrix.determinant < 0, out var expanded);
                    if (expanded.geometry != null) splits.Add(id, expanded);
                }
                else if (charts.TryGetValue(id, out var prior) && prior.Geometry == geometry &&
                    GeometrySignature(mesh) == prior.Signature) uv = prior.UV;
                else throw new FormatException("Missing current UV2 geometry");
                if (complete)
                    for (int i = 0; i < uv.Length; ++i) uv[i] = Vector2.Scale(uv[i], scale) + offset;
                next[id] = new Chart { Geometry = geometry, Lighting = lighting, Page = page.ToString(), UV = uv };
            }
            RequireBulk(next.Values.Select(c => c.Lighting).Distinct().Count() <= 1, "Mixed lighting revisions");
            var needed = new HashSet<string>(next.Values.Select(c => c.Page));
            if (complete) RequireBulk(next.Count == changes.Count && incoming.Count == needed.Count,
                "Missing renderer, clear or page");
            RequireBulk(incoming.Keys.All(id => needed.Contains(id.ToString())), "Unreferenced atlas page");
            foreach (var key in needed)
                if (!incoming.ContainsKey(ulong.Parse(key)))
                    RequireBulk(bulkPages.ContainsKey(key) && pages.TryGetValue(key, out var tex) && tex &&
                        directLights[key].OrderBy(x => x).SequenceEqual(direct.OrderBy(x => x)) &&
                        SupportsDirect(key, replace), "Missing or incompatible atlas page");
            long geometryMs = clock.ElapsedMilliseconds;
            var writes = new Dictionary<long, (BlendityLink link, Mesh mesh)>();
            var undo = new HashSet<UObj>();
            foreach (long id in touched)
            {
                if (!next.ContainsKey(id) && (!charts.ContainsKey(id) || !Objects.ContainsKey(id))) continue;
                var mesh = TargetMesh(id, out var go);
                var link = go.GetComponent<BlendityLink>();
                var renderer = go.GetComponent<MeshRenderer>();
                var maps = LightmapSettings.lightmaps;
                int index = renderer.lightmapIndex;
                RequireBulk(((replace && next.ContainsKey(id)) || (renderer.lightmapScaleOffset == new Vector4(1,1,0,0) &&
                    ((uint)index >= maps.Length || (link.BakedPage && maps[index]?.lightmapColor == link.BakedPage &&
                    !maps[index].lightmapDir && !maps[index].shadowMask)) &&
                    (maps.Length == 0 || LightmapSettings.lightmapsMode == LightmapsMode.NonDirectional))) &&
                    (!link.BakedPage || (link.BakedMesh == mesh && link.BakedGeometry == GeometrySignature(mesh))),
                    "Keeping native lighting or edited mesh");
                if (next.TryGetValue(id, out var target))
                {
                    RequireBulk(renderer.enabled && go.activeInHierarchy &&
                        (GameObjectUtility.GetStaticEditorFlags(go) & StaticEditorFlags.ContributeGI) != 0, "Not a static GI target");
                    var existing = mesh.uv2;
                    if (splits.ContainsKey(id) || !existing.SequenceEqual(target.UV))
                        writes.Add(id, (link, mesh));
                    RequireBulk(existing.Length == 0 || link.BakedPage ||
                        (existing.Length == target.UV.Length && existing.Zip(target.UV, (a,b) => a == b).All(x => x)),
                        "Keeping local UV2");
                }
                undo.Add(link);
                undo.Add(renderer);
                undo.Add(mesh);
                if (link.BakedDirectLights != null)
                    foreach (var lamp in link.BakedDirectLights)
                        if (lamp)
                        {
                            undo.Add(lamp);
                            undo.Add(lamp.GetComponent<Light>());
                            foreach (var copy in PlacementLights(lamp)) undo.Add(copy);
                        }
            }
            foreach (long id in direct)
            {
                RequireBulk(ValidDirectOwner(id, replace),
                    "Missing or locally baked direct light");
                undo.Add(Objects[id].GetComponent<BlendityLink>());
                undo.Add(Objects[id].GetComponent<Light>());
                foreach (var copy in PlacementLights(Objects[id].GetComponent<BlendityLink>())) undo.Add(copy);
            }
            // Gather every prospective write before asking for the dependency
            // union. A read-only atlas never needs a project scan.
            long validationMs = clock.ElapsedMilliseconds;
            long dependencyMs = 0;
            var dependencies = new Lazy<HashSet<string>>(() =>
            {
                long start = clock.ElapsedMilliseconds;
                var targets = new HashSet<string>(StringComparer.Ordinal);
                foreach (var item in writes.Values)
                {
                    string path = AssetDatabase.GetAssetPath(item.mesh);
                    RequireBulk(!string.IsNullOrEmpty(path), "Missing atlas mesh path");
                    targets.Add(path);
                }
                var used = AtlasDependencies(root.gameObject.scene.path, targets);
                dependencyMs = clock.ElapsedMilliseconds - start;
                return used;
            });
            foreach (var item in writes)
                changed[item.Key] = CheckedMeshSlot(item.Value.link, 0, item.Value.mesh, dependencies);
            long ownershipMs = clock.ElapsedMilliseconds;
            var oldBindings = bindings.ToArray();
            var oldPages = new Dictionary<string, Texture2D>(pages);
            var oldDirect = new Dictionary<string, long[]>(directLights);
            var oldMaps = LightmapSettings.lightmaps;
            if (replace && !NeedsSceneDetach())
                RequireBulk(oldMaps.Length + needed.Count <= 65534, "Insufficient lightmap slots");
            var native = new NativeLightingSnapshot(root.gameObject.scene);
            foreach (var renderer in undo.OfType<Renderer>()) native.Capture(renderer);
            var oldUsers = new Dictionary<BlendityLink,int>(lightUsers);
            if (undo.Count > 0) Undo.RegisterCompleteObjectUndo(undo.Where(o => o).ToArray(), "Import Blendity lighting");
            long undoMs = clock.ElapsedMilliseconds;
            long pagesMs, applyMs;
            try
            {
                foreach (var record in incoming) StagePage(record.Key, record.Value, direct);
                pagesMs = clock.ElapsedMilliseconds;
                // A page shared by two targets is still in use until both have detached.
                // Release all validated assignments before allocating any replacement.
                foreach (long id in touched)
                {
                    if (!next.ContainsKey(id) && (!charts.ContainsKey(id) || !Objects.ContainsKey(id))) continue;
                    ClearPage(Objects[id]);
                }
                ReuseAtlasSlots(root.gameObject.scene, needed);
                foreach (long id in touched)
                {
                    if (!next.TryGetValue(id, out var chart)) continue;
                    var go = Objects[id];
                    var mesh = OwnMesh(go);
                    if (splits.TryGetValue(id, out var expanded))
                    {
                        var staged = BuildMesh(expanded.geometry, mesh.name, expanded.tangents);
                        try { EditorUtility.CopySerialized(staged, mesh); }
                        finally { UObj.DestroyImmediate(staged); }
                    }
                    if (changed.ContainsKey(id)) mesh.uv2 = chart.UV;
                    if (replace) OverrideNativeLighting(go, direct);
                    ApplyPage(go, mesh, chart.Page);
                    RequireBulk(go.GetComponent<BlendityLink>().BakedPage == pages[chart.Page], "Failed atlas application");
                    chart.Signature = GeometrySignature(mesh);
                }
                applyMs = clock.ElapsedMilliseconds;
                // Keep the managed fingerprint in step with the saved UV2. Publish
                // expanded source indices only after all owners passed admission.
                foreach (var item in changed) PersistChange(item.Value, OwnMesh(Objects[item.Key]));
                foreach (var item in splits) meshes[item.Key] = item.Value.geometry;
            }
            catch
            {
                bindings.Clear();
                foreach (var item in oldBindings) bindings.Add(item.Key, item.Value);
                pages.Clear();
                foreach (var item in oldPages) pages.Add(item.Key, item.Value);
                directLights.Clear();
                foreach (var item in oldDirect) directLights.Add(item.Key, item.Value);
                native.Restore();
                lightUsers.Clear();
                foreach (var item in oldUsers) lightUsers.Add(item.Key, item.Value);
                throw;
            }
            foreach (long id in touched)
            {
                // Retire pending supplemental GLBs only after the atlas succeeded.
                // Their V round trip can change exact UV2 bits on the shared mesh.
                if (next.ContainsKey(id)) bindings.Remove(id);
                if (Objects.TryGetValue(id, out var go) && go) installed[id] = go.GetComponent<BlendityLink>().BakedPage;
            }
            charts = next;
            foreach (var key in bulkPages.Keys) if (!needed.Contains(key)) DropPage(key);
            bulkPages.Clear();
            foreach (var key in needed) bulkPages.Add(key, true);
            long totalMs = clock.ElapsedMilliseconds;
            if (totalMs >= 100)
                Debug.Log($"Blendity atlas ms total={totalMs} geometry={geometryMs} validation={validationMs - geometryMs} " +
                    $"dependencies={dependencyMs} ownership={ownershipMs - validationMs - dependencyMs} undo={undoMs - ownershipMs} " +
                    $"stage={pagesMs - undoMs} apply={applyMs - pagesMs} persist={totalMs - applyMs} " +
                    $"targets={changes.Count} writes={changed.Count} pages={incoming.Count}");
        }
    }
}
