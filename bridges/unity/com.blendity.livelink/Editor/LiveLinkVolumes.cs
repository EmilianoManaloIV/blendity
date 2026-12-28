// SPDX-License-Identifier: GPL-2.0-or-later
using System.Collections.Generic;
using System.Linq;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using Map = System.Collections.Generic.Dictionary<string, object>;
using static Blendity.LiveLink.VolumeWire;

namespace Blendity.LiveLink
{
    public sealed partial class LiveLinkApplier
    {
        readonly Dictionary<long, string> volumeSources = new Dictionary<long, string>();
        readonly Dictionary<string, VolumeWire> volumeTransactions = new Dictionary<string, VolumeWire>();
        readonly Dictionary<string, System.Action> previews = new Dictionary<string, System.Action>();

        // Release partial member lists after 30 seconds without progress. Retain the
        // transaction's sequence so a delayed tail cannot resurrect it.
        readonly Dictionary<VolumeWire, double> deadlines = new Dictionary<VolumeWire, double>();
        internal void ExpireVolumes(double now)
        {
            if (deadlines.Count == 0) return;
            foreach (var pair in deadlines.Where(p => now >= p.Value).ToArray())
            {
                pair.Key.Clear();
                deadlines.Remove(pair.Key);
            }
        }

        public bool HasVolumePreview => previews.Count != 0 && root;

        public void PersistVolumeGroups()
        {
            if (!HasVolumePreview || Application.isPlaying) return;
            foreach (var commit in previews.Values) commit();
            previews.Clear();
            EditorSceneManager.MarkSceneDirty(root.gameObject.scene);
        }

        // Build the scene index once. A legacy sync retires every owner, even in scenes
        // without any groups, so never rescan the hierarchy on an owner retirement.
        readonly Dictionary<string, List<BlendityVolumeGroup>> groupsById =
            new Dictionary<string, List<BlendityVolumeGroup>>();
        readonly HashSet<BlendityVolumeGroup> installedVolumes = new HashSet<BlendityVolumeGroup>();

        readonly Dictionary<string, List<BlendityPart>> analyticById = new Dictionary<string, List<BlendityPart>>();

        void IndexVolumes()
        {
            // Keep ownership independent of the runtime references. Either the group
            // component or a generated collider may have been removed while offline.
            foreach (var part in root.GetComponentsInChildren<BlendityPart>(true))
            {
                if (part.Role != "volume" || string.IsNullOrEmpty(part.ColliderId)) continue;
                if (!analyticById.TryGetValue(part.ColliderId, out var parts))
                    analyticById[part.ColliderId] = parts = new List<BlendityPart>();
                parts.Add(part);
            }
            foreach (Transform child in root)
            {
                var group = child.GetComponent<BlendityVolumeGroup>();
                if (!group || string.IsNullOrEmpty(group.GroupId)) continue;
                if (!groupsById.TryGetValue(group.GroupId, out var list))
                    groupsById[group.GroupId] = list = new List<BlendityVolumeGroup>();
                list.Add(group);
                installedVolumes.Add(group);
            }
        }

        public void ResetVolumeGroups() => ClearVolumes(true);
        internal void DisconnectVolumes() => ClearVolumes(false);

        void ClearVolumes(bool full)
        {
            foreach (var group in installedVolumes.Where(g => g).ToArray())
                if (full || !group.persisted) RetireVolume(group);
            installedVolumes.RemoveWhere(g => !g);
            foreach (var id in analyticById.Keys.ToArray())
                if (full || !groupsById.TryGetValue(id, out var groups) || !groups.Any(g => g && g.persisted))
                    ReleaseAnalytics(id);
            previews.Clear();
            deadlines.Clear();
            volumeTransactions.Clear();
            volumeSources.Clear();
        }

        void InvalidateVolumes(GameObject owner, bool deleting)
        {
            if (installedVolumes.Count == 0) return;
            var colliders = ColliderGroup(owner.transform);
            foreach (var group in installedVolumes.Where(g => g).ToArray())
                foreach (var c in group.Triggers)
                    if (c && (c.transform.parent == owner.transform || (colliders && c.transform.parent == colliders)) &&
                        (deleting || c.GetComponent<BlendityPart>()?.Role == BlendityPart.ColliderRole))
                    {
                        RetireVolume(group);
                        break;
                    }
        }

        static void ReleaseAnalytic(BlendityPart marker)
        {
            var go = marker.gameObject;
            if (marker.GeneratedCollider && marker.GeneratedCollider.gameObject == go)
                Object.DestroyImmediate(marker.GeneratedCollider);
            var hull = marker.GeneratedHull;
            if (hull && !EditorUtility.IsPersistent(hull) &&
                !Resources.FindObjectsOfTypeAll<MeshCollider>().Any(c => c.sharedMesh == hull) &&
                !Resources.FindObjectsOfTypeAll<MeshFilter>().Any(f => f.sharedMesh == hull))
                Object.DestroyImmediate(hull);
            var relay = go.GetComponent<BlendityVolumeRelay>();
            if (relay) Object.DestroyImmediate(relay);
            if (go.transform.childCount == 0 && go.GetComponents<Component>().Length == 2)
                Object.DestroyImmediate(go);
            else Object.DestroyImmediate(marker);
        }

        void ReleaseAnalytics(string id)
        {
            if (!analyticById.TryGetValue(id, out var parts)) return;
            analyticById.Remove(id);
            foreach (var marker in parts)
                if (marker && marker.Role == "volume" && marker.ColliderId == id) ReleaseAnalytic(marker);
        }

        void RetireVolume(BlendityVolumeGroup group)
        {
            installedVolumes.Remove(group);
            previews.Remove(group.GroupId);
            group.Retire();
            group.persisted = false;
            ReleaseAnalytics(group.GroupId);
            EditorUtility.SetDirty(group);
            if (!Application.isPlaying) EditorSceneManager.MarkSceneDirty(group.gameObject.scene);
        }

        void OnVolumeGroup(LiveLinkMessage message)
        {
            var j = message.Json;
            string id = j.GetString("group");
            Id(id);
            ulong seq = Id(j.GetString("seq"));
            if (!volumeTransactions.TryGetValue(id, out var tx))
                volumeTransactions[id] = tx = new VolumeWire();
            double now = EditorApplication.timeSinceStartup;
            if (deadlines.TryGetValue(tx, out var deadline) && now >= deadline)
            {
                tx.Clear();
                deadlines.Remove(tx);
            }
            if (seq < tx.Sequence || (seq == tx.Sequence && !tx.Pending)) return;
            try
            {
                deadlines.Remove(tx);
                if (seq > tx.Sequence)
                {
                    tx.Clear();
                    tx.Sequence = seq;
                    if (!groupsById.TryGetValue(id, out var matches))
                        groupsById[id] = matches = new List<BlendityVolumeGroup>();
                    matches.RemoveAll(g => !g);
                    foreach (var g in matches) RetireVolume(g);
                    previews.Remove(id);
                    ReleaseAnalytics(id);
                    Check(matches.Count <= 1);
                    if (j.GetString("op") == "remove" || j.GetString("op") == "unavailable") return;
                }
                Check(j.GetString("op") == "set");
                if (!tx.Append(j, message.VolumeBytes))
                {
                    deadlines[tx] = now + 30;
                    return;
                }
                InstallVolume(id, j, tx.Members);
                tx.Clear();
            }
            catch (System.FormatException e)
            {
                tx.Clear();
                Debug.LogWarning("Volume group " + id + " rejected: " + e.Message);
            }
        }

        static bool AdapterProfile(BlendityVolumeEffect p)
        {
            if (!p.valid || p.version != 1 || string.IsNullOrEmpty(p.fieldsJson)) return false;
            if (string.IsNullOrEmpty(p.key) && p.purpose != "post_processing" &&
                p.purpose != "water" && p.purpose != "environment") return false;
            try { return VolumeAdapters.ValidFields(p.purpose, MiniJson.Parse(p.fieldsJson) as Map); }
            catch (System.FormatException) { return false; }
        }

        [MenuItem("CONTEXT/BlendityVolumeGroup/Prepare Local Volume Adapters")]
        static void PrepareAdapters(MenuCommand command)
        {
            var group = (BlendityVolumeGroup)command.context;
            if (Application.isPlaying || !group.persisted || EditorUtility.IsPersistent(group)) return;
            var adapter = group.GetComponent<VolumeAdapters>();
            if (!adapter) adapter = Undo.AddComponent<VolumeAdapters>(group.gameObject);
            Undo.RecordObject(adapter, "Prepare Local Volume Adapters");
            var source = new SerializedObject(group);
            SerializedProperty Read(string field) => source.FindProperty(field);
            var effects = Read("effects");
            var profiles = new List<BlendityVolumeEffect>();
            var bindings = adapter.bindings.ToList();
            var existing = new HashSet<string>(bindings.Where(b => b != null).Select(b => b.id));
            for (int i = 0; i < effects.arraySize; ++i)
            {
                var row = effects.GetArrayElementAtIndex(i);
                string Text(string name) => row.FindPropertyRelative(name).stringValue;
                var profile = new BlendityVolumeEffect {
                    id = Text("id"), key = Text("key"), purpose = Text("purpose"), fieldsJson = Text("fieldsJson"),
                    valid = row.FindPropertyRelative("valid").boolValue,
                    version = row.FindPropertyRelative("version").intValue
                };
                if (!AdapterProfile(profile)) continue;
                profiles.Add(profile);
                if (!existing.Add(profile.id))
                    continue;
                bindings.Add(new VolumeAdapters.Binding {
                    group = group.GroupId, id = profile.id, purpose = profile.purpose,
                    key = profile.key, fieldsJson = profile.fieldsJson
                });
            }
            adapter.bindings = bindings.ToArray();
            adapter.Install(group.GroupId, Read("priority").intValue, Read("weight").floatValue,
                Read("distance").floatValue, Read("transition").floatValue, (uint)Read("mask").longValue,
                Read("actors").boolValue, Read("cameras").boolValue, Read("listeners").boolValue, profiles.ToArray());
            PrefabUtility.RecordPrefabInstancePropertyModifications(adapter);
            EditorUtility.SetDirty(adapter);
            EditorSceneManager.MarkSceneDirty(group.gameObject.scene);
        }

        void InstallVolume(string id, Map j, List<Map> members)
        {
            Check(j.Get("name") is string && j.Get("enabled") is bool && j.Get("actors") is bool &&
                j.Get("cameras") is bool && j.Get("listeners") is bool && ColliderVector(j, "color", 4));
            Check(j.GetFloats("color").All(x => x >= 0 && x <= 1));
            int priority = (int)Number(j, "priority", int.MinValue, int.MaxValue, true);
            uint mask = (uint)Number(j, "mask", 0, uint.MaxValue, true);
            float weight = (float)Number(j, "weight", 0, 1);
            float distance = (float)Number(j, "distance", 0, float.MaxValue);
            float transition = (float)Number(j, "transition", 0, float.MaxValue);
            var effects = Effects(j);
            var triggers = new HashSet<Collider>();
            var created = new List<BlendityPart>();
            var byOwner = new Dictionary<long, Dictionary<string, Collider>>();
            var all = new HashSet<long>();
            try
            {
                foreach (var m in members)
                {
                    if (!m.GetBool("enabled")) continue;
                    long ownerId = CheckedOwner(m.GetString("owner"));
                    Check(Objects.TryGetValue(ownerId, out var owner) && owner);
                    string shape = m.GetString("shape");
                    if (shape == "box" || shape == "convex")
                        triggers.Add(Analytic(owner.transform, id, m, created));
                    else
                    {
                        Check(volumeSources.TryGetValue(ownerId, out var source) && source == m.GetString("source"));
                        if (!byOwner.TryGetValue(ownerId, out var parts))
                            byOwner[ownerId] = parts = TriggerIndex(owner.transform);
                        if (shape == "part")
                        {
                            Check(parts.TryGetValue(m.GetString("part"), out var c));
                            triggers.Add(c);
                        }
                        else if (all.Add(ownerId)) triggers.UnionWith(parts.Values);
                    }
                }
                var group = groupsById[id].SingleOrDefault();
                if (!group)
                {
                    var go = new GameObject("Blendity Volume " + id);
                    go.transform.SetParent(root, false);
                    group = go.AddComponent<BlendityVolumeGroup>();
                    groupsById[id].Add(group);
                }
                group.name = "Blendity Volume " + id + " " + j.GetString("name");
                var colliders = triggers.ToArray();
                void Configure(bool persist)
                {
                    if (!group || colliders.Any(c => !c || !c.isTrigger)) return;
                    bool active = (persist || Application.isPlaying) && j.GetBool("enabled") && colliders.Length > 0;
                    foreach (var part in created) part.GeneratedCollider.enabled = active;
                    group.Configure(id, active, priority, weight, distance, transition, mask,
                        j.GetBool("actors"), j.GetBool("cameras"), j.GetBool("listeners"), colliders, effects);
                    var adapter = group.GetComponent<VolumeAdapters>();
                    if (adapter)
                    {
                        adapter.Install(id, priority, weight, distance, transition, mask,
                            j.GetBool("actors"), j.GetBool("cameras"), j.GetBool("listeners"), effects.Where(AdapterProfile).ToArray());
                        EditorUtility.SetDirty(adapter);
                    }
                    group.persisted = persist;
                    EditorUtility.SetDirty(group);
                }
                Configure(false);
                installedVolumes.Add(group);
                if (created.Count > 0) analyticById[id] = created;
                if (!Application.isPlaying)
                {
                    previews[id] = () => Configure(true);
                    EditorSceneManager.MarkSceneDirty(root.gameObject.scene);
                }
            }
            catch
            {
                foreach (var marker in created) if (marker) ReleaseAnalytic(marker);
                throw;
            }
        }

        static Dictionary<string, Collider> TriggerIndex(Transform owner)
        {
            var parts = new Dictionary<string, Collider>();
            foreach (Transform child in ColliderGroup(owner) ?? owner)
            {
                var marker = child.GetComponent<BlendityPart>();
                if (!marker || marker.Role != BlendityPart.ColliderRole) continue;
                var c = marker.GeneratedCollider;
                Check(c && c.gameObject == child.gameObject);
                if (!c.isTrigger) continue;
                Id(marker.ColliderId);
                Check(c.enabled && !parts.ContainsKey(marker.ColliderId) && child.GetComponents<Collider>().Length == 1);
                parts.Add(marker.ColliderId, c);
            }
            Check(parts.Count > 0);
            return parts;
        }

        static long CheckedOwner(string s)
        {
            ulong n = Id(s);
            Check(n <= 9007199254740991UL);
            return (long)n;
        }

        static Collider Analytic(Transform owner, string id, Map m, List<BlendityPart> created)
        {
            Check(ColliderVector(m, "local", 16));
            var matrix = new Matrix4x4();
            var values = m.GetFloats("local");
            for (int i = 0; i < 16; i++) matrix[i] = values[i];
            Check(matrix.GetRow(3).Equals(new Vector4(0, 0, 0, 1)));
            CheckPartMatrix(matrix, false);
            CheckPartMatrix(owner.localToWorldMatrix * matrix, false);
            var go = new GameObject("Volume " + id + " member " + m.GetString("id"), typeof(BlendityPart));
            var part = go.GetComponent<BlendityPart>();
            created.Add(part);
            part.Role = "volume";
            part.ColliderId = id;
            var t = go.transform;
            t.SetParent(owner, false);
            t.localPosition = matrix.GetColumn(3);
            t.localRotation = Quaternion.LookRotation(matrix.GetColumn(2), matrix.GetColumn(1));
            t.localScale = new Vector3(matrix.GetColumn(0).magnitude * Mathf.Sign(matrix.determinant),
                matrix.GetColumn(1).magnitude, matrix.GetColumn(2).magnitude);
            if (m.GetString("shape") == "box")
            {
                Check(ColliderVector(m, "half", 3));
                var h = m.GetFloats("half");
                Check(Mathf.Min(h) > 0);
                var box = go.AddComponent<BoxCollider>();
                part.GeneratedCollider = box;
                box.size = 2 * new Vector3(h[0], h[1], h[2]);
            }
            else
            {
                var points = m.GetList("vertices");
                Check(points.Count >= 4 && points.Count <= 128);
                var vertices = new Vector3[points.Count];
                var indices = new List<int>();
                for (int i = 0; i < points.Count; i++)
                {
                    var v = points[i] as List<object>;
                    Check(v != null && v.Count == 3 && v.All(x => x is double d && System.Math.Abs(d) <= 1e6));
                    vertices[i] = new Vector3((float)(double)v[0], (float)(double)v[1], (float)(double)v[2]);
                    // Convex cooking uses the point cloud. Reference every point in the input mesh.
                    if (i >= 2) indices.AddRange(new[] { 0, i - 1, i });
                }
                part.GeneratedHull = new Mesh { vertices = vertices, triangles = indices.ToArray() };
                var hull = go.AddComponent<MeshCollider>();
                part.GeneratedCollider = hull;
                hull.convex = true;
                hull.sharedMesh = part.GeneratedHull;
                Check(go.activeInHierarchy && hull.bounds.size.sqrMagnitude > 0);
            }
            part.GeneratedCollider.isTrigger = true;
            part.GeneratedCollider.enabled = false;
            return part.GeneratedCollider;
        }
    }
}
