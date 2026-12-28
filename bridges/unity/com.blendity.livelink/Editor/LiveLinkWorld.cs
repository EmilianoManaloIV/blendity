// SPDX-License-Identifier: GPL-2.0-or-later
// Round 380: Live Link's LODs and colliders (docs/LIVELINK.md, `lod`, `lodmesh`, `collider`) - an LOD Group with the
// object's renderer as level 0 and child renderers <name>_LOD<n> for the rest; a child "Blendity Collider" with a Box,
// Sphere, Capsule or Mesh Collider. The bridge's children carry a BlendityPart, so a rename or the user's own children
// and colliders never confuse them (review 380).
using System.Collections.Generic;
using System.Linq;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Blendity.LiveLink
{
    public sealed partial class LiveLinkApplier
    {
        const int MaxLevels = 4;  // (Blendity's LODGroupComponent::kMax)
        const double ColliderSettle = 0.5;  // (seconds a deforming mesh stands still before its Mesh or Convex collider is cooked again)
        const double MeshSettle = 0.5;
        const string MeshFolder = "Assets/Blendity Live Link/Meshes";
        readonly Dictionary<Mesh, double> meshStale = new Dictionary<Mesh, double>();
        readonly Dictionary<long, List<float>> lodScreens = new Dictionary<long, List<float>>();
        readonly Dictionary<long, bool> lodCull = new Dictionary<long, bool>();
        readonly Dictionary<long, Dictionary<string, object>> colliderMsgs = new Dictionary<long, Dictionary<string, object>>();
        readonly Dictionary<long, double> colliderStale = new Dictionary<long, double>();  // (a deformed mesh's collider: when it was last deformed)

        // Unity unwrapping can renumber seam vertices. Match ordered triangle corners
        // within each material, never a bag of positions or the first coincident vertex.
        static bool AlignNativeOrder(GlbMesh source, Vector3[] vertices, int[][] triangles)
        {
            int count = vertices.Length;
            if (count == 0 || count != source.VertexCount || triangles.Length != source.Submeshes.Count)
                return false;
            var toNative = new int[count];
            var used = new bool[count];
            int mapped = 0;
            bool reordered = false;
            for (int part = 0; part < triangles.Length; ++part)
            {
                var incoming = source.Submeshes[part];
                var native = triangles[part];
                if (native.Length != incoming.Length || native.Length % 3 != 0) return false;
                for (int corner = 0; corner < native.Length; ++corner)
                {
                    int i = incoming[corner], j = native[corner];
                    if ((uint)i >= count || (uint)j >= count) return false;
                    if (toNative[i] != 0)
                    {
                        if (toNative[i] != j + 1) return false;
                        continue;
                    }
                    var v = vertices[j];
                    if (used[j] || v.x != source.Positions[3*i] || v.y != source.Positions[3*i+1] ||
                        v.z != source.Positions[3*i+2]) return false;
                    used[j] = true;
                    toNative[i] = j + 1;
                    reordered |= i != j;
                    ++mapped;
                }
            }
            if (mapped != count) return false;
            if (!reordered) return true;

            // Deformation, normal smoothing and bulk lightmap corners index the
            // cached GLB by the actual renderer vertex, including after a cold load.
            T[] Reorder<T>(T[] values, int width)
            {
                var output = new T[values.Length];
                for (int i = 0; i < count; ++i)
                    System.Array.Copy(values, width*i, output, width*(toNative[i]-1), width);
                return output;
            }
            source.Positions = Reorder(source.Positions, 3);
            source.Normals = Reorder(source.Normals, 3);
            source.Uvs = Reorder(source.Uvs, 2);
            source.VertexOf = Reorder(source.VertexOf, 1);
            source.NormalGroup = Reorder(source.NormalGroup, 1);
            for (int i = 0; i < count; ++i) source.NormalGroup[i] = toNative[source.NormalGroup[i]] - 1;
            source.Submeshes.Clear();
            source.Submeshes.AddRange(triangles);
            return true;
        }

        // The native-chart path can still update UV0 and normals. Apply the same
        // paired ownership and fingerprint checks as a complete replacement.
        NativeMesh CheckedMeshSlot(BlendityLink link, int level, Mesh owned)
        {
            if (scope == null) return null;
            var row = ReadMesh(link.MeshAssetGuid(level));
            if (row == null || row.owner != link.Id || row.level != level || !owned ||
                !CanUpdate(row, link.gameObject, owned))
                throw new System.InvalidOperationException("Keeping an edited or unverified Unity mesh.");
            return row;
        }

        bool KeepNativeMesh(long id, GameObject go, GlbMesh source)
        {
            var renderer = go.GetComponent<MeshRenderer>();
            var link = go.GetComponent<BlendityLink>();
            if (!renderer || !link || link.Id != id || link.Kind != "mesh" || !go.transform.IsChildOf(root) ||
                go.scene != root.gameObject.scene || go.GetComponent<SkinnedMeshRenderer>() ||
                source.Joints != null || source.Targets.Count != 0) return false;
            int slot = renderer.lightmapIndex;
            if (slot < 0 || slot >= 65534) return false;
            var maps = LightmapSettings.lightmaps;
            if (slot >= maps.Length || maps[slot] == null || !maps[slot].lightmapColor) return false;

            var mesh = OwnMesh(go);
            if (!mesh || !mesh.isReadable || mesh.blendShapeCount != 0 ||
                mesh.vertexCount != source.VertexCount || mesh.subMeshCount != source.Submeshes.Count ||
                !mesh.HasVertexAttribute(UnityEngine.Rendering.VertexAttribute.TexCoord1)) return false;
            string path = AssetDatabase.GetAssetPath(mesh);
            if (!path.StartsWith(MeshFolder + "/", System.StringComparison.Ordinal) ||
                !path.EndsWith(".asset", System.StringComparison.OrdinalIgnoreCase) ||
                AssetDatabase.AssetPathToGUID(path) != link.MeshAssetGuid(0) ||
                AssetDatabase.LoadMainAssetAtPath(path) != mesh) return false;

            var row = CheckedMeshSlot(link, 0, mesh);
            var triangles = new int[mesh.subMeshCount][];
            for (int i = 0; i < triangles.Length; ++i)
            {
                if (mesh.GetTopology(i) != MeshTopology.Triangles) return false;
                triangles[i] = mesh.GetTriangles(i);
            }
            if (!AlignNativeOrder(source, mesh.vertices, triangles)) return false;

            // Preserve the native buffer and chart. An ordinary message cannot
            // authorize a lighting override, but UV0 and normals still belong to it.
            source.LightmapUvs.Clear();
            var normals = ToVectors(source.Normals);
            var uv = new Vector2[source.VertexCount];
            for (int i = 0; i < uv.Length; ++i)
                uv[i] = new Vector2(source.Uvs[2*i], source.Uvs[2*i+1]);
            bool updateNormals = !mesh.normals.SequenceEqual(normals);
            bool updateUV = !mesh.uv.SequenceEqual(uv);
            if (updateNormals) mesh.normals = normals;
            if (updateUV) mesh.uv = uv;
            if (updateNormals || updateUV) PersistChange(row, mesh);
            return true;
        }

        // The scene's GUID for this slot is the ownership record. A renderer can reference any mesh.
        Mesh StoreMesh(GameObject go, int level, Mesh mesh)
        {
            try
            {
                var link = go.GetComponent<BlendityLink>();
                string guid = link.MeshAssetGuid(level);
                string path = string.IsNullOrEmpty(guid) ? "" : AssetDatabase.GUIDToAssetPath(guid);
                var owned = path.StartsWith(MeshFolder + "/", System.StringComparison.Ordinal) &&
                            path.EndsWith(".asset", System.StringComparison.OrdinalIgnoreCase)
                    ? AssetDatabase.LoadMainAssetAtPath(path) as Mesh
                    : null;
                var row = string.IsNullOrEmpty(guid) ? null : CheckedMeshSlot(link, level, owned);
                if (owned)
                {
                    // After the base mesh has rendered, CopySerialized can leave Unity drawing
                    // the previous vertex buffer even though Mesh.uv2 reads back correctly.
                    // A channel write invalidates it. MarkModified and UploadMeshData alone do not.
                    const UnityEngine.Rendering.VertexAttribute chart = UnityEngine.Rendering.VertexAttribute.TexCoord1;
                    bool hadChart = owned.HasVertexAttribute(chart);
                    EditorUtility.CopySerialized(mesh, owned);
                    if (mesh.HasVertexAttribute(chart)) owned.uv2 = mesh.uv2;
                    else if (hadChart) owned.uv2 = System.Array.Empty<Vector2>();
                    PersistChange(row, owned);
                    return owned;
                }

                EnsureAssetFolder("Assets", "Blendity Live Link");
                EnsureAssetFolder("Assets/Blendity Live Link", "Meshes");
                if (scope == null)
                    path = AssetDatabase.GenerateUniqueAssetPath(MeshFolder + "/Mesh " + link.Id + " LOD " + level + ".asset");
                else
                {
                    row = new NativeMesh { owner = link.Id, level = level, scope = journal, token = System.Guid.NewGuid().ToString("N") };
                    path = row.Path;
                    RecoveryBundle.CheckPath(path);
                    if (System.IO.File.Exists(path) || System.IO.File.Exists(path + ".meta") ||
                        AssetDatabase.GenerateUniqueAssetPath(path) != path)
                        throw new System.IO.IOException("Occupied Unity mesh path.");
                }
                AssetDatabase.CreateAsset(mesh, path);
                guid = AssetDatabase.AssetPathToGUID(path);
                if (string.IsNullOrEmpty(guid) || AssetDatabase.LoadMainAssetAtPath(path) != mesh)
                    throw new System.IO.IOException("Live Link could not create a mesh asset at " + path);
                if (row != null) RegisterMesh(row, guid);
                link.SetMeshAssetGuid(level, guid);
                EditorUtility.SetDirty(link);
                PrefabUtility.RecordPrefabInstancePropertyModifications(link);
                return mesh;
            }
            finally
            {
                if (mesh && !EditorUtility.IsPersistent(mesh))
                    Object.DestroyImmediate(mesh);
            }
        }

        static void EnsureAssetFolder(string parent, string name)
        {
            string path = parent + "/" + name;
            if (AssetDatabase.IsValidFolder(path))
                return;
            string guid = AssetDatabase.CreateFolder(parent, name);
            if (AssetDatabase.GUIDToAssetPath(guid) != path)
                throw new System.IO.IOException("Live Link could not create the mesh folder " + path);
        }

        static void MeshSceneChanged(GameObject go)
        {
            if (!Application.isPlaying && go.scene.IsValid())
                EditorSceneManager.MarkSceneDirty(go.scene);
        }

        void MeshChanged(Mesh mesh)
        {
            meshStale[mesh] = EditorApplication.timeSinceStartup;
        }

        // ------------------------------------------------------------ LODs

        void OnLod(Dictionary<string, object> j)
        {
            long id = j.GetId("id");
            GameObject go;
            if (!Objects.TryGetValue(id, out go) || go == null)
                return;
            var screens = new List<float>();
            foreach (var s in j.GetList("screen") ?? new List<object>())
                screens.Add(System.Convert.ToSingle(s));
            lodScreens[id] = screens;
            lodCull[id] = j.GetBool("cull");
            TrimLevels(go, screens.Count);
            MeshSceneChanged(go);
            if (!HasGroup(id))
            {
                var group = go.GetComponent<LODGroup>();
                if (group)
                    Object.DestroyImmediate(group);
                return;
            }
            SetLods(id, go);
        }

        /* A group to keep: two levels or more, or one that culls (Unity's "cull small props far away"). */
        bool HasGroup(long id)
        {
            List<float> screens;
            return lodScreens.TryGetValue(id, out screens) && (screens.Count >= 2 || (screens.Count == 1 && lodCull[id]));
        }

        void OnLodMesh(Dictionary<string, object> j, byte[] bin)
        {
            long id = j.GetId("id");
            int level = (int)j.GetNumber("level");
            GameObject go;
            List<float> screens;
            if (!Objects.TryGetValue(id, out go) || go == null || level < 1 || level >= MaxLevels)
                return;
            if (!lodScreens.TryGetValue(id, out screens) || level >= screens.Count)
                return;  // (a level the group no longer has: built before it shrank or went - review 380)
            var mesh = StoreMesh(go, level, BuildMesh(GlbReader.ReadMesh(bin), go.name + "_LOD" + level));
            var mf = LevelObject(go, level).GetComponent<MeshFilter>();
            mf.sharedMesh = mesh;
            PrefabUtility.RecordPrefabInstancePropertyModifications(mf);
            SetLods(id, go);
            MeshSceneChanged(go);
        }

        static BlendityPart Part(GameObject go, string role, int number)
        {
            foreach (Transform t in go.transform)
            {
                var p = t.GetComponent<BlendityPart>();
                if (p != null && p.Role == role && p.Number == number)
                    return p;
            }
            return null;
        }

        static GameObject LevelObject(GameObject go, int level)
        {
            var p = Part(go, BlendityPart.Level, level);
            if (p != null)
                return p.gameObject;
            var levelGo = new GameObject(go.name + "_LOD" + level, typeof(MeshFilter), typeof(MeshRenderer), typeof(BlendityPart));
            levelGo.GetComponent<BlendityPart>().Number = level;
            levelGo.transform.SetParent(go.transform, false);
            return levelGo;
        }

        static void TrimLevels(GameObject go, int levels)
        {
            for (int level = Mathf.Max(levels, 1); level < MaxLevels; level++)
            {
                var p = Part(go, BlendityPart.Level, level);
                if (p != null)
                    Object.DestroyImmediate(p.gameObject);
            }
        }

        /* The group's levels: level 0 the object's own renderer, the others its level children wearing its materials and
         * named for it; each shown while the object stands at least its screen size of the view's height (Unity's
         * transition height, as Blendity's lod_level picks), the last down to nothing unless it culls. */
        void SetLods(long id, GameObject go)
        {
            if (!HasGroup(id))
                return;
            var screens = lodScreens[id];
            var own = go.GetComponent<Renderer>();
            var lods = new LOD[screens.Count];
            for (int level = 0; level < screens.Count; level++)
            {
                var r = level == 0 ? own : LevelRenderer(go, level);
                if (level > 0 && r && own)
                {
                    r.sharedMaterials = own.sharedMaterials;
                    r.name = go.name + "_LOD" + level;
                }
                float to = level + 1 < screens.Count || lodCull[id] ? screens[level] : 0f;
                lods[level] = new LOD(Mathf.Clamp01(to), r ? new[] { r } : new Renderer[0]);
            }
            var group = go.GetComponent<LODGroup>();
            if (!group)
                group = go.AddComponent<LODGroup>();
            group.SetLODs(lods);
            group.RecalculateBounds();
        }

        static Renderer LevelRenderer(GameObject go, int level)
        {
            var p = Part(go, BlendityPart.Level, level);
            return p != null ? p.GetComponent<Renderer>() : null;
        }

        // ------------------------------------------------------------ colliders

        /* The collider on a child of its own ("Blendity Collider", made again each time): the user's colliders on the
         * object are left alone. */
        public string LightingNotice { get; private set; }
        readonly Dictionary<long, ulong> lightRevisions = new Dictionary<long, ulong>();
        readonly Dictionary<long, List<GameObject>> emitters = new Dictionary<long, List<GameObject>>();
        readonly HashSet<long> newLights = new HashSet<long>();

        // Connections get new appliers. Keep stamps for the same component across reconnect
        // and domain reload, but never claim an unknown component on a reopened project.
        static string StampKey(long id, Component component)
        {
#if UNITY_6000_5_OR_NEWER
            var identity = component.GetEntityId();
#else
            var identity = component.GetInstanceID();
#endif
            return "Blendity.Lighting." + component.gameObject.scene.handle + "." + id + "." +
                component.GetType().Name + "." + identity;
        }

        static string LightStamp(long id, string json) => Hash128.Compute(id + ":" + json).ToString();

        static void Stamp(long id, Component component)
        {
            string json = EditorJsonUtility.ToJson(component);
            SessionState.SetString(StampKey(id, component), json);
            if (!(component is Light)) return;
            var link = component.GetComponent<BlendityLink>();
            if (!link || link.Id != id || string.IsNullOrEmpty(link.LightingCopyStamp)) return;
            string stamp = LightStamp(id, json);
            if (link.LightingCopyStamp == stamp) return;
            link.LightingCopyStamp = stamp;
            EditorUtility.SetDirty(link);
            PrefabUtility.RecordPrefabInstancePropertyModifications(link);
        }

        static bool StillLinked(long id, Component component)
        {
            string json = EditorJsonUtility.ToJson(component);
            string previous = SessionState.GetString(StampKey(id, component), "");
            if (previous.Length != 0) return previous == json;
            if (!(component is Light)) return false;
            var link = component.GetComponent<BlendityLink>();
            return link && link.Id == id && link.LightingCopyStamp == LightStamp(id, json);
        }

        partial void Offer1094(Dictionary<string, int> features)
        {
            features["lights"] = features["probes"] = features["environment"] = 1;
            features["lighting126"] = 1;
            if (SupportsVolumePackage()) features["volumes126"] = 1;
        }

        partial void Inspect1094()
        {
            if (!string.IsNullOrEmpty(LightingNotice))
                EditorGUILayout.HelpBox(LightingNotice, MessageType.Info);
            if (Selection.activeGameObject != null && Selection.activeGameObject.TryGetComponent<ReflectionProbe>(out var selected)
                && selected.mode == UnityEngine.Rendering.ReflectionProbeMode.Realtime &&
                GUILayout.Button("Recapture selected linked reflection probe"))
            {
                LightingNotice = "Select a linked reflection probe.";
                var link = selected.GetComponent<BlendityLink>();
                if (link != null)
                    LightingNotice = TryRecaptureReflection(link.Id, out int render, out string issue)
                        ? "Requested reflection render " + render + "." : issue;
            }
            if (pendingSH != null && GUILayout.Button("Preview imported SH on matching baked probes"))
            {
                if (!TryPreviewProbes(pendingPositions, pendingSH, out string reason))
                    LightingNotice = reason;
                else LightingNotice = "Previewing imported SH. Sky contribution depends on source bake.";
            }
            if (previewProbes != null && GUILayout.Button("Restore previous probes")) EndProbePreview();
        }

        partial void Close1094()
        {
            foreach (long id in new List<long>(emitters.Keys)) RetireEmitters(id);
            lightRevisions.Clear();
            newLights.Clear();
            probeRevisions.Clear();
            groupRevisions.Clear();
            volumeTargets.Clear();
            probeBounds.Clear();
            ImportedProbeBounds = default;
            pendingOwner = 0;
            pendingPositions = null;
            pendingSH = null;
            EndProbePreview();
            LightingNotice = null;
        }

        void RetireEmitters(long id)
        {
            if (emitters.TryGetValue(id, out var old))
                foreach (var go in old)
                    if (go != null) Object.DestroyImmediate(go);
            emitters.Remove(id);
        }

        static Vector3 LightingVector(Dictionary<string, object> j, string key)
        {
            var a = j.GetList(key);
            if (a.Count != 3) throw new System.FormatException(key);
            return new Vector3(Photometry.Element(a, 0),
                               Photometry.Element(a, 1), Photometry.Element(a, 2));
        }

        static Quaternion LightingRotation(Dictionary<string, object> j)
        {
            Vector3 forward = LightingVector(j, "forward"), up = LightingVector(j, "up");
            if (!(Mathf.Abs(forward.sqrMagnitude - 1) <= 0.0001f &&
                  Mathf.Abs(up.sqrMagnitude - 1) <= 0.0001f && Mathf.Abs(Vector3.Dot(forward, up)) <= 0.0001f))
                throw new System.FormatException("light frame");
            return Quaternion.LookRotation(forward, up);
        }

        partial void Receive1094(LiveLinkMessage m, ref bool handled)
        {
            var j = m.Json;
            if (m.Type == "sync") { Close1094(); return; }
            if (m.Type == "object")
            {
                long key = j.GetId("id");
                if (j.GetString("kind") == "light" && (!Objects.TryGetValue(key, out var existing) ||
                    existing == null || existing.GetComponent<BlendityLink>()?.Kind != "light"))
                    newLights.Add(key);
                else if (j.GetString("kind") != "light") newLights.Remove(key);
                return;
            }
            if (m.Type == "delete")
            {
                long key = j.GetId("id");
                RetireEmitters(key);
                lightRevisions.Remove(key);
                newLights.Remove(key);
                ForgetProbe(key);
                groupRevisions.Remove(key);
                volumeTargets.Remove(key);
                return;
            }
            if (m.Type == "light")
            {
                long key = j.GetId("id");
                if (!Objects.TryGetValue(key, out var go) || go == null) return;
                var light = go.GetComponent<Light>();
                if (light == null) return;
                handled = true;
                if (!newLights.Remove(key) && !StillLinked(key, light))
                {
                    LightingNotice = "Keeping locally edited light.";
                    return;
                }
                bool wasArea = light.type == RectangleLight || light.type == LightType.Disc;
                light.enabled = true;
                OnLight(j);
                if (wasArea && j.GetString("type") != "area") light.lightmapBakeType = LightmapBakeType.Realtime;
                if (j.GetString("type") == "area")
                {
                    light.lightmapBakeType = LightmapBakeType.Baked;
                    LightingNotice = "Area light requires a Unity bake for this preview.";
                }
                Stamp(key, light);
                return;
            }
            if (m.Type != "ll125_lights") return;
            handled = true;
            if (!Bound || j.GetString("feature") != "lights" || j.GetNumber("v") != 1) return;
            var body = j.GetDict("body") ?? j;
            if (!long.TryParse(j.GetString("owner"), out long id) || id <= 0 ||
                !ulong.TryParse(j.GetString("revision"), out ulong revision) || revision == 0 ||
                id > 9007199254740991L || !Objects.TryGetValue(id, out var owner) || owner == null)
            {
                LightingNotice = "Missing lighting owner or revision.";
                return;
            }
            try
            {
                if (body.GetString("type") == "probe") ReceiveProbe(id, revision, body);
                else if (body.GetString("type") == "probe_group") ReceiveGroup(id, revision, owner, body);
                else if (body.GetString("type") == "lights") ReceiveEmitters(id, revision, owner, body);
                else LightingNotice = "Unsupported lighting record. Keeping native settings.";
            }
            catch (System.FormatException error) { LightingNotice = "Rejected lighting field " + error.Message; }
        }


        void ReceiveEmitters(long id, ulong revision, GameObject owner, Dictionary<string, object> body)
        {
            if (lightRevisions.TryGetValue(id, out ulong last) && revision <= last) return;
            var source = body.Get("lights") as List<object>;
            if (source == null || source.Count > 128) throw new System.FormatException("lights");
            var legacy = owner.GetComponent<Light>();
            if (legacy != null && !StillLinked(id, legacy))
            {
                LightingNotice = "Keeping local light instead of imported emitters.";
                return;
            }
            if (source.Count == 0)
            {
                RetireEmitters(id);
                if (legacy != null)
                {
                    legacy.enabled = false;
                    Stamp(id, legacy);
                }
                lightRevisions[id] = revision;
                return;
            }
            var staged = new List<GameObject>();
            bool bake = false, assumed = false;
            try
            {
                foreach (var value in source)
                {
                    var j = value as Dictionary<string, object>;
                    if (j == null || Photometry.Code(j, "ordinal", 127) != staged.Count)
                        throw new System.FormatException("ordinal");
                    var go = new GameObject("Blendity emitter " + staged.Count);
                    staged.Add(go);
                    go.SetActive(false);
                    go.hideFlags = HideFlags.HideAndDontSave;
                    go.transform.SetParent(owner.transform, false);
                    go.transform.SetPositionAndRotation(LightingVector(j, "position"), LightingRotation(j));
                    bake |= ConfigureEmitter(go.AddComponent<Light>(), j);
                    assumed |= j.GetNumber("unit") == 0;
                }
            }
            catch
            {
                foreach (var go in staged) Object.DestroyImmediate(go);
                throw;
            }
            if (legacy != null && staged.Count != 0)
            {
                // Keep the linked component (including cookie, masks and baked-light ownership).
                var first = staged[0];
                if ((first.transform.position - legacy.transform.position).sqrMagnitude > 1e-6f ||
                    (first.GetComponent<Light>().type != LightType.Point &&
                     Vector3.Dot(first.transform.forward, legacy.transform.forward) < 0.9999f))
                {
                    foreach (var go in staged) Object.DestroyImmediate(go);
                    throw new System.FormatException("primary pose differs from linked transform");
                }
                ConfigureEmitter(legacy, (Dictionary<string, object>)source[0]);
                legacy.enabled = true;
                Stamp(id, legacy);
                Object.DestroyImmediate(first);
                staged.RemoveAt(0);
            }
            RetireEmitters(id);
            emitters[id] = staged;
            foreach (var go in staged) go.SetActive(true);
            lightRevisions[id] = revision;
            LightingNotice = (assumed ? "Assumed source units. " : "") + "Unity intensity is approximate." +
                (bake ? " Bake required for area or indirect lighting." : "");
        }

        static bool ConfigureEmitter(Light light, Dictionary<string, object> j)
        {
            int kind = Photometry.Code(j, "kind", 4), mode = Photometry.Code(j, "mode", 2);
            float width = Photometry.Number(j, "width_m"), height = Photometry.Number(j, "height_m");
            if (!Photometry.TryIntensity(kind, Photometry.Code(j, "unit", 4), Photometry.Code(j, "assumed_unit", 4),
                                         Photometry.Number(j, "intensity"), width, height, out float intensity))
                throw new System.FormatException("intensity unit or unsupported ellipse");
            Vector3 c = LightingVector(j, "color");
            float kelvin = Photometry.Number(j, "kelvin", 0, 40000);
            if (c.x < 0 || c.y < 0 || c.z < 0 || (kelvin > 0 && kelvin < 1000))
                throw new System.FormatException("color or kelvin");
            Color color = new Color(c.x, c.y, c.z);
            if (kelvin > 0) color *= Mathf.CorrelatedColorTemperatureToRGB(kelvin);
            light.type = kind == 0 ? LightType.Directional : kind == 1 ? LightType.Point :
                         kind == 2 ? LightType.Spot : kind == 3 ? RectangleLight : LightType.Disc;
            light.lightmapBakeType = kind >= 3 || mode == 2 ? LightmapBakeType.Baked :
                                     mode == 1 ? LightmapBakeType.Mixed : LightmapBakeType.Realtime;
            light.color = color.gamma;
            light.intensity = intensity;
            light.range = Photometry.Number(j, "range_m", float.Epsilon);
            if (kind == 2)
            {
                light.spotAngle = Photometry.Number(j, "outer_deg", 1, 179);
                light.innerSpotAngle = Photometry.Number(j, "inner_deg", 0, light.spotAngle);
            }
            if (kind >= 3) light.areaSize = kind == 4 ? new Vector2(width / 2, width / 2) : new Vector2(width, height);
            int shadow = Photometry.Code(j, "shadows", 2);
            light.shadows = shadow == 0 ? LightShadows.None : shadow == 1 ? LightShadows.Hard : LightShadows.Soft;
            light.shadowStrength = Photometry.Number(j, "shadow_strength", 0, 1);
            light.shadowRadius = Photometry.Number(j, "shadow_radius_m");
            light.shadowAngle = Photometry.Number(j, "shadow_angle_deg", 0, 90);
            return kind >= 3 || mode != 0;
        }

        void ImportReflection(long id, Dictionary<string, object> body, Vector3 center, Vector3 size, Vector3 eye)
        {
            int mode = Photometry.Code(body, "mode", 2);
            float near = Photometry.Number(body, "near_m", float.Epsilon);
            float far = Photometry.Number(body, "far_m");
            int resolution = Photometry.Code(body, "resolution", 2048);
            double mask = body.GetNumber("mask", double.NaN);
            if (far <= near || resolution < 16 || !Mathf.IsPowerOfTwo(resolution) ||
                !(mask >= int.MinValue && mask <= int.MaxValue && mask == (int)mask) ||
                !(body.Get("projection") is bool) || !(body.Get("hdr") is bool) ||
                (Objects[id].transform.position - eye).sqrMagnitude > 1e-6f)
                throw new System.FormatException("reflection settings or capture eye");

            var offset = center - eye;
            var settings = new Dictionary<string, object> {
                {"id", (double)id}, {"mode", mode == 0 ? "baked" : mode == 1 ? "realtime" : "custom"},
                {"size", body.Get("size_m")}, {"offset", new List<object>{ -(double)offset.x, (double)offset.y, (double)offset.z }},
                {"projection", body.GetBool("projection")}, {"hdr", body.GetBool("hdr")},
                {"blend", (double)Photometry.Number(body, "blend_m")}, {"intensity", (double)Photometry.Number(body, "intensity")},
                {"importance", (double)Photometry.Code(body, "importance", int.MaxValue)}, {"resolution", (double)resolution},
                {"near", (double)near}, {"far", (double)far}, {"mask", mask}
            };
            OnReflectionProbe(settings);
        }

        public bool TryRecaptureReflection(long id, out int renderId, out string reason)
        {
            renderId = -1;
            reason = "Select an active linked realtime reflection probe. Bake or assign custom probes separately.";
            if (!Objects.TryGetValue(id, out var go) || go == null) return false;
            var probe = go.GetComponent<ReflectionProbe>();
            if (probe == null || !StillLinked(id, probe) || !probe.isActiveAndEnabled ||
                probe.mode != UnityEngine.Rendering.ReflectionProbeMode.Realtime || SystemInfo.graphicsDeviceType == UnityEngine.Rendering.GraphicsDeviceType.Null)
                return false;
            renderId = probe.RenderProbe();
            if (renderId < 0) return false;
            reason = null;
            return true;
        }


        /* Round 401: a Reflection Probe on the object itself (Unity's own component), its fields as Blendity holds them;
         * "none" takes it off. */
        void OnReflectionProbe(Dictionary<string, object> j)
        {
            GameObject go;
            if (!Objects.TryGetValue(j.GetId("id"), out go) || go == null)
                return;
            var probe = go.GetComponent<ReflectionProbe>();
            long id = j.GetId("id");
            if (probe != null && !StillLinked(id, probe))
            {
                LightingNotice = "Keeping local reflection probe.";
                return;
            }
            if (j.GetBool("none"))
            {
                if (probe != null) SessionState.EraseString(StampKey(id, probe));
                if (probe != null)
                    Object.DestroyImmediate(probe);
                return;
            }
            if (probe == null)
                probe = go.AddComponent<ReflectionProbe>();
            string mode = j.GetString("mode", "baked");
            bool headless = SystemInfo.graphicsDeviceType == UnityEngine.Rendering.GraphicsDeviceType.Null;
            if (headless && mode == "realtime") probe.enabled = false;
            if (mode == "realtime")
            {
                // Setting realtime mode with OnAwake can start a cubemap render immediately,
                // including on a null graphics device. Only explicit capture may schedule one.
                probe.refreshMode = UnityEngine.Rendering.ReflectionProbeRefreshMode.ViaScripting;
            }
            probe.mode = mode == "realtime" ? UnityEngine.Rendering.ReflectionProbeMode.Realtime
                       : mode == "custom" ? UnityEngine.Rendering.ReflectionProbeMode.Custom : UnityEngine.Rendering.ReflectionProbeMode.Baked;
            if (headless && mode != "realtime") probe.enabled = true;
            probe.size = Scale(j.GetFloats("size", 10, 10, 10));
            probe.center = Position(j.GetFloats("offset", 0, 0, 0));
            probe.boxProjection = j.GetBool("projection");
            probe.intensity = (float)j.GetNumber("intensity", 1);
            probe.blendDistance = (float)j.GetNumber("blend", 1);
            probe.importance = (int)j.GetNumber("importance", 1);
            probe.resolution = (int)j.GetNumber("resolution", 128);
            probe.hdr = j.GetBool("hdr", true);
            probe.nearClipPlane = (float)j.GetNumber("near", 0.3);
            probe.farClipPlane = (float)j.GetNumber("far", 1000);
            if (j.ContainsKey("mask")) probe.cullingMask = (int)j.GetNumber("mask");
            Stamp(id, probe);
            LightingNotice = "Reflection settings imported. Recapture separately in Unity.";
        }

        static Transform ColliderGroup(Transform owner)
        {
            var link = owner.GetComponent<BlendityLink>();
            // Keep tracking a moved folder until its generated parts have been retired.
            return link && link.ColliderRoot && !link.ColliderRoot.GetComponent<BlendityLink>() ? link.ColliderRoot : null;
        }

        static Transform EnsureColliderGroup(GameObject owner)
        {
            var existing = ColliderGroup(owner.transform);
            if (existing) return existing;
            var link = owner.GetComponent<BlendityLink>();
            var group = new GameObject("Colliders").transform;
            group.SetParent(owner.transform, false);
            link.ColliderRoot = group;
            EditorUtility.SetDirty(link);
            PrefabUtility.RecordPrefabInstancePropertyModifications(link);
            return group;
        }

        void RetireColliders(GameObject go, long id)
        {
            colliderMsgs.Remove(id);
            colliderStale.Remove(id);
            // Staged AC2 cleanup uses the same owner ID as the installed set.
            if (Objects.TryGetValue(id, out var linked) && linked == go)
            {
                volumeSources.Remove(id);
                InvalidateVolumes(go, false);
            }
            installedSets.Remove(go);
            HashSet<Mesh> retired = null;
            // Also clean flat parts left by earlier receivers, including an uncommitted stage.
            RetireParts(go.transform, ref retired);
            var group = ColliderGroup(go.transform);
            var source = go.GetComponent<BlendityLink>();
            if (source && source.PackedBoxes != null && source.PackedBoxes.Length != 0)
            {
                foreach (var box in source.PackedBoxes)
                    if (box && group && box.transform == group) Object.DestroyImmediate(box);
                source.PackedBoxes = null;
                source.PackedBoxIds = null;
                EditorUtility.SetDirty(source);
                PrefabUtility.RecordPrefabInstancePropertyModifications(source);
            }
            if (group)
            {
                RetireParts(group, ref retired);
                bool empty = group.childCount == 0 && group.GetComponents<Component>().Length == 1;
                // A manually edited group must not silently transform or disable the next snapshot.
                // Leave any manual contents where they are and release our reference.
                if (empty || group.parent != go.transform || !group.gameObject.activeSelf ||
                    group.localPosition != Vector3.zero || group.localRotation != Quaternion.identity ||
                    group.localScale != Vector3.one || group.GetComponents<Component>().Length != 1)
                {
                    var link = go.GetComponent<BlendityLink>();
                    link.ColliderRoot = null;
                    EditorUtility.SetDirty(link);
                    PrefabUtility.RecordPrefabInstancePropertyModifications(link);
                    if (empty) Object.DestroyImmediate(group.gameObject);
                }
            }
            if (retired == null) return;
            // A user can reuse a generated mesh in a manual component, including in another scene.
            foreach (var c in Resources.FindObjectsOfTypeAll<MeshCollider>()) retired.Remove(c.sharedMesh);
            foreach (var f in Resources.FindObjectsOfTypeAll<MeshFilter>()) retired.Remove(f.sharedMesh);
            foreach (var mesh in retired) Object.DestroyImmediate(mesh);
        }

        static void RetireParts(Transform parent, ref HashSet<Mesh> retired)
        {
            for (int i = parent.childCount - 1; i >= 0; --i)
            {
                var marker = parent.GetChild(i).GetComponent<BlendityPart>();
                if (!marker || marker.Role != BlendityPart.ColliderRole) continue;
                var holder = marker.gameObject;
                var owned = marker.GeneratedCollider;
                // Migrate pre-compound holders, which only carried the role.
                if (!owned && string.IsNullOrEmpty(marker.ColliderId)) owned = holder.GetComponent<Collider>();
                if (owned && owned.gameObject == holder)
                {
                    var relay = holder.GetComponent<BlendityVolumeRelay>();
                    if (relay && owned.isTrigger) Object.DestroyImmediate(relay);
                    Object.DestroyImmediate(owned);
                }
                if (marker.GeneratedHull && !EditorUtility.IsPersistent(marker.GeneratedHull))
                {
                    if (retired == null) retired = new HashSet<Mesh>();
                    retired.Add(marker.GeneratedHull);
                }
                if (holder.transform.childCount == 0 && holder.GetComponents<Component>().Length == 2)
                    Object.DestroyImmediate(holder);
                else Object.DestroyImmediate(marker); // preserve manual additions
            }
        }

        static bool ColliderVector(Dictionary<string, object> p, string key, int count)
        {
            var a = p.GetList(key);
            if (a.Count != count) return false;
            foreach (var v in a)
                if (!(v is double) || !(System.Math.Abs((double)v) <= 1e6)) return false;
            return true;
        }

        static bool ValidCompound(Dictionary<string, object> j)
        {
            var parts = j.GetList("parts");
            if (j.GetString("shape") != "none" || parts.Count < 1) return false;
            var ids = new HashSet<string>();
            foreach (var value in parts)
            {
                var p = value as Dictionary<string, object>;
                string id = p.GetString("part");
                ulong number;
                if (id.Length < 1 || id.Length > 20 || !ulong.TryParse(id, out number) || number == 0 ||
                    number.ToString(System.Globalization.CultureInfo.InvariantCulture) != id || !ids.Add(id) ||
                    !ColliderVector(p, "center", 3) || !ColliderVector(p, "size", 3) || !ColliderVector(p, "rotation", 4))
                    return false;
                var q = Rotation(p.GetFloats("rotation"));
                var size = p.GetFloats("size");
                double r = p.GetNumber("radius", -1), h = p.GetNumber("height", -1);
                if (Mathf.Abs(Quaternion.Dot(q, q) - 1) > 0.0002f || !(r >= 0 && r <= 1e6 && h >= 0 && h <= 1e6))
                    return false;
                switch (p.GetString("shape"))
                {
                    case "box": if (Mathf.Min(size[0], size[1], size[2]) < 0.002f) return false; break;
                    case "sphere": if (r < 0.001) return false; break;
                    case "capsule": if (r < 0.001 || h <= 2 * r) return false; break;
                    default: return false;
                }
            }
            return true;
        }

        void OnCollider(Dictionary<string, object> j)
        {
            long id = j.GetId("id");
            bool compound = j.ContainsKey("parts");
            if (compound && colliderVersions.Count != 0) return;
            GameObject go;
            if (!Objects.TryGetValue(id, out go) || go == null) return;
            RetireColliders(go, id);
            // A malformed authoritative snapshot retires stale collision, never a partial body.
            if (compound && !ValidCompound(j)) return;
            string shape = j.GetString("shape");
            if (!compound && (shape == "none" || shape == "")) return;
            colliderMsgs[id] = j;
            var group = EnsureColliderGroup(go);
            if (!compound) MakeCollider(go, j, false, group);
            else foreach (Dictionary<string, object> part in j.GetList("parts")) MakeCollider(go, part, true, group);
        }

        static BlendityPart MakeCollider(GameObject go, Dictionary<string, object> p, bool compound, Transform group = null)
        {
            string id = compound ? p.GetString("part") : "single";
            var holder = new GameObject(compound ? "Blendity Collider " + id : "Blendity Collider", typeof(BlendityPart));
            var marker = holder.GetComponent<BlendityPart>();
            marker.Role = BlendityPart.ColliderRole;
            marker.ColliderId = id;
            holder.transform.SetParent(group ? group : go.transform, false);
            if (compound)
            {
                holder.transform.localPosition = Position(p.GetFloats("center"));
                holder.transform.localRotation = Rotation(p.GetFloats("rotation")).normalized;
            }
            AddCollider(holder, go, p.GetString("shape"), p, compound);
            marker.GeneratedCollider = holder.GetComponent<Collider>();
            return marker;
        }

        static void AddCollider(GameObject holder, GameObject go, string shape, Dictionary<string, object> j, bool compound)
        {
            var center = compound ? Vector3.zero : Position(j.GetFloats("center", 0, 0, 0));
            if (shape == "box")
            {
                var box = holder.AddComponent<BoxCollider>();
                box.center = center;
                box.size = Scale(j.GetFloats("size", 1, 1, 1));
                return;
            }
            if (shape == "sphere")
            {
                var sphere = holder.AddComponent<SphereCollider>();
                sphere.center = center;
                sphere.radius = (float)j.GetNumber("radius", 0.5);
                return;
            }
            if (shape == "capsule")
            {
                var capsule = holder.AddComponent<CapsuleCollider>();
                capsule.center = center;
                capsule.radius = (float)j.GetNumber("radius", 0.5);
                capsule.height = (float)j.GetNumber("height", 2);
                capsule.direction = 1;  // (up Y, as Blendity's)
                return;
            }
            var mc = holder.AddComponent<MeshCollider>();
            if (shape == "hull" && compound)
            {
                var marker = holder.GetComponent<BlendityPart>();
                marker.GeneratedHull = BuildHull(j);
                mc.convex = true;
                mc.sharedMesh = marker.GeneratedHull;
                return;
            }
            mc.sharedMesh = OwnMesh(go);
            mc.convex = shape == "convex";
        }

        /* A mesh sent again: its Mesh or Convex collider takes the new one. */
        void ColliderAgain(long id)
        {
            Dictionary<string, object> j;
            if (colliderMsgs.TryGetValue(id, out j))
                OnCollider(j);
        }

        /* A mesh deformed: its Mesh or Convex collider is cooked again once the mesh has stood still. */
        void ColliderDeformed(long id)
        {
            Dictionary<string, object> j;
            if (colliderMsgs.TryGetValue(id, out j) && (j.GetString("shape") == "mesh" || j.GetString("shape") == "convex"))
                colliderStale[id] = EditorApplication.timeSinceStartup;
        }

        /// <summary>Apply deferred saves and collision cooking after the affected mesh settles.</summary>
        public void Settle() { Settle(false); }

        /// <summary>Finish pending mesh writes and collision cooking before disconnect or scene save.</summary>
        public void FlushMeshAssets() { Settle(true); }

        void Settle(bool flush)
        {
            double now = EditorApplication.timeSinceStartup;
            if (meshStale.Count != 0)
            {
                var due = new List<Mesh>();
                foreach (var kv in meshStale)
                    if (flush || now - kv.Value >= MeshSettle)
                        due.Add(kv.Key);
                foreach (var mesh in due)
                {
                    if (mesh && EditorUtility.IsPersistent(mesh))
                    {
                        EditorUtility.SetDirty(mesh);
                        AssetDatabase.SaveAssetIfDirty(mesh);
                    }
                    meshStale.Remove(mesh);
                }
            }
            if (colliderStale.Count != 0)
            {
                var due = new List<long>();
                foreach (var kv in colliderStale)
                    if (flush || now - kv.Value >= ColliderSettle)
                        due.Add(kv.Key);
                foreach (long id in due)
                {
                    colliderStale.Remove(id);
                    if (Objects.TryGetValue(id, out var go) && go &&
                        appliedMeshes.TryGetValue(id, out var mesh) && mesh && OwnMesh(go) == mesh)
                        ColliderAgain(id);
                }
            }
        }

        static Mesh OwnMesh(GameObject go)
        {
            var mf = go.GetComponent<MeshFilter>();
            if (mf)
                return mf.sharedMesh;
            var smr = go.GetComponent<SkinnedMeshRenderer>();
            return smr ? smr.sharedMesh : null;
        }
    }
}
