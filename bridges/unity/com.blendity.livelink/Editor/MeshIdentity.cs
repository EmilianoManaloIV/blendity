// SPDX-License-Identifier: GPL-2.0-or-later
using System.Collections.Generic;
using System.Linq;
using UnityEditor;
using UnityEngine;

namespace Blendity.LiveLink
{
    public sealed partial class LiveLinkApplier
    {
        // Names are labels, never identity. Older scenes without provenance keep
        // any differing local label. The source still names the underlying mesh.
        void UpdateSourceLabel(GameObject go, string source)
        {
            var link = go.GetComponent<BlendityLink>();
            if (!link || string.IsNullOrEmpty(source)) return;
            bool legacy = string.IsNullOrEmpty(link.LastSourceLabel);
            // An artist can opt back in by restoring the source label.
            string expected = link.KeepLocalLabel ? link.LastSourceLabel : link.LastWrittenLabel;
            bool local = go.name != source && (legacy || go.name != expected);
            if (legacy && local)
                Debug.LogWarning("Blendity kept a local name without a recorded source: " + go.name, go);
            if (link.LastSourceLabel == source && local == link.KeepLocalLabel) return;
            if (!local && go.name != source)
            {
                for (int level = 1; level < MaxLevels; ++level)
                {
                    var part = Part(go, BlendityPart.Level, level);
                    if (!part || part.name != go.name + "_LOD" + level) continue;
                    part.name = source + "_LOD" + level;
                    PrefabUtility.RecordPrefabInstancePropertyModifications(part.gameObject);
                }
                go.name = source;
            }
            link.LastSourceLabel = source;
            if (!local) link.LastWrittenLabel = source;
            link.KeepLocalLabel = local;
            EditorUtility.SetDirty(link);
            PrefabUtility.RecordPrefabInstancePropertyModifications(link);
            PrefabUtility.RecordPrefabInstancePropertyModifications(go);
            MeshSceneChanged(go);
            if (link.Kind == "mesh") pendingLabels[link] = EditorApplication.timeSinceStartup;
        }

        static string MeshLabel(BlendityLink link, int level)
        {
            string label = string.IsNullOrEmpty(link.LastSourceLabel) ? link.name : link.LastSourceLabel;
            return level == 0 ? label : label + "_LOD" + level;
        }

        // A rename can arrive without a geometry frame. Defer it long enough
        // for a following mesh update to include both changes in one save.
        readonly Dictionary<BlendityLink, double> pendingLabels = new Dictionary<BlendityLink, double>();

        void SettleLabels(double now, bool flush, System.Func<bool> yield)
        {
            if (pendingLabels.Count == 0) return;
            foreach (var entry in pendingLabels.ToArray())
            {
                if (!flush && now - entry.Value < MeshSettle) continue;
                if (yield != null && yield()) return;
                var link = entry.Key;
                pendingLabels.Remove(link);
                if (!link || !Objects.TryGetValue(link.Id, out var go) || link.gameObject != go ||
                    link.MeshFrozen || link.ArchivedByLink || !root || !go.transform.IsChildOf(root)) continue;
                if (scope == null && !string.IsNullOrEmpty(link.ProjectScope)) continue;
                if (scope != null)
                {
                    if (link.ProjectScope != journal || Unlinked(link.Id)) continue;
                    try { CheckLocal(); }
                    catch (System.FormatException e) { Debug.LogWarning(e.Message, go); continue; }
                }
                for (int level = 0; level < MaxLevels; ++level)
                {
                    string guid = link.MeshAssetGuid(level);
                    if (string.IsNullOrEmpty(guid) || link.Borrows(level) || link.FrozenMesh(level)) continue;
                    var filter = PlacementFilter(go, level);
                    var mesh = level == 0 ? OwnMesh(go) : filter ? filter.sharedMesh : null;
                    if (!mesh) continue;
                    string path = AssetDatabase.GetAssetPath(mesh);
                    if (!path.StartsWith(scope == null ? MeshFolder + "/" : "Assets/", System.StringComparison.Ordinal) ||
                        AssetDatabase.AssetPathToGUID(path) != guid || AssetDatabase.LoadMainAssetAtPath(path) != mesh)
                        continue;
                    try
                    {
                        // A matching label cannot write an asset. Avoid scanning every project dependency for it.
                        if (LabelMatches(link, level, mesh.name, path)) continue;
                        var row = CheckedMeshSlot(link, level, mesh);
                        if (RepairLabel(link, level, mesh, row, true)) PersistChange(row, mesh);
                    }
                    catch (System.InvalidOperationException e)
                    {
                        if (scope != null) RememberRepair(link, level, e.Message, false);
                        else Debug.LogWarning("Blendity kept the mesh name: " + e.Message, go);
                    }
                }
            }
        }

        static bool LabelMatches(BlendityLink link, int level, string name, string path)
        {
            return name == System.IO.Path.GetFileNameWithoutExtension(path) &&
                   name == SafeMeshStem(MeshLabel(link, level));
        }

        static string SafeMeshStem(string source)
        {
            var chars = source.Select(c => c < 32 || "<>:\"/\\|?*".IndexOf(c) >= 0 ? '_' : c).ToArray();
            string stem = new string(chars).Trim(' ', '.');
            if (stem.Length == 0) return "Mesh";
            if (stem.Length > 96) stem = stem.Substring(0, char.IsHighSurrogate(stem[95]) ? 95 : 96).TrimEnd(' ', '.');
            var first = stem.Split('.')[0].TrimEnd().ToUpperInvariant();
            if (first == "CON" || first == "PRN" || first == "AUX" || first == "NUL" ||
                first.Length == 4 && (first.StartsWith("COM") || first.StartsWith("LPT")) && char.IsDigit(first[3]))
                stem = "_" + stem;
            return stem;
        }

        static string FreeMeshPath(string stem, NativeMesh row)
        {
            string path = MeshFolder + "/" + stem + ".asset";
            if (AssetDatabase.GenerateUniqueAssetPath(path) != path || System.IO.File.Exists(path + ".meta"))
            {
                string folder = row?.token ?? System.Guid.NewGuid().ToString("N");
                path = MeshFolder + "/" + folder + "/" + stem + ".asset";
                RecoveryBundle.CheckPath(path);
                EnsureAssetFolder(MeshFolder, folder);
            }
            if (string.IsNullOrEmpty(path)) throw new System.InvalidOperationException("No available mesh filename.");
            RecoveryBundle.CheckPath(path);
            if (System.IO.File.Exists(path) || System.IO.File.Exists(path + ".meta") || System.IO.Directory.Exists(path))
                throw new System.InvalidOperationException("Review the occupied mesh filename.");
            return path;
        }

        bool RepairLabel(BlendityLink link, int level, Mesh mesh, NativeMesh row, bool settled = false)
        {
            string label = SafeMeshStem(MeshLabel(link, level));
            string path = AssetDatabase.GetAssetPath(mesh);
            string stem = System.IO.Path.GetFileNameWithoutExtension(path);
            // A moved managed asset belongs at the artist's chosen location.
            bool moved = row != null && path != row.Path;
            bool aligned = moved || stem == label;
            if (aligned && mesh.name == stem) return false;
            string guid = link.MeshAssetGuid(level);
            foreach (var other in Resources.FindObjectsOfTypeAll<BlendityLink>())
            {
                for (int slot = 0; slot < MaxLevels; ++slot)
                {
                    if (other == link && slot == level) continue;
                    // Verified followers share the owner's label by design.
                    if (other.MeshAssetGuid(slot) != guid && (!other.FollowsMesh(slot, guid) ||
                        !string.IsNullOrEmpty(link.ProjectScope) && other.ProjectScope == link.ProjectScope)) continue;
                    if (MeshLabel(other, slot) == label) continue;
                    Debug.LogWarning("Blendity kept the shared mesh name. Review the names on " + link.name +
                        " and " + other.name + ".", link);
                    return false;
                }
            }
            if (!aligned)
            {
                // Unity can reload a mesh wrapper on rename. Keep live geometry
                // frames on the same native object until the label settles.
                if (!settled && row != null && !string.IsNullOrEmpty(row.fileStem) && mesh.name == stem)
                {
                    if (!pendingLabels.ContainsKey(link)) pendingLabels[link] = EditorApplication.timeSinceStartup;
                    return false;
                }
                string target = FreeMeshPath(label, row);
                string error = AssetDatabase.MoveAsset(path, target);
                if (error.Length != 0 || AssetDatabase.AssetPathToGUID(target) != guid ||
                    AssetDatabase.LoadMainAssetAtPath(target) != mesh)
                    throw new System.InvalidOperationException("Cannot rename managed mesh. " + error);
                stem = System.IO.Path.GetFileNameWithoutExtension(target);
                if (row != null)
                {
                    row.fileStem = stem;
                    row.nested = target != MeshFolder + "/" + stem + ".asset";
                    row.data = RecoveryBundle.Digest(target);
                    row.meta = RecoveryBundle.Digest(target + ".meta");
                    row.nameLine = SerializedName(target);
                    SaveMesh(row);
                }
            }
            if (mesh.name == stem) return false;
            mesh.name = stem;
            return true;
        }

        // Only an intact, already bound ordinary mesh can bypass the project
        // scan. A possible recovery, label change or write needs CheckedMeshSlot.
        bool ReadOnlyReplay(BlendityLink link, Mesh owned, Mesh incoming, string path) =>
            !link.BakedPage && !link.BakedMesh && ReadOnlyOwner(link, owned, path) &&
            SameStoredGeometry(owned, incoming);

        bool ReadOnlyOwner(BlendityLink link, Mesh owned, string path)
        {
            if (scope == null || !scope.Ready || !owned || !owned.isReadable || !root ||
                link.Kind != "mesh" || link.ProjectScope != journal || link.ArchivedByLink ||
                pendingLabels.ContainsKey(link) ||
                incidents.ContainsKey((journal, link.Id, 0)) || !participants.Contains(link.Id) ||
                Deleted(link.Id) || Unlinked(link.Id) || omittedOwners.Contains(link.Id)) return false;
            var go = link.gameObject;
            if (!Objects.TryGetValue(link.Id, out var current) || current != go ||
                !go.transform.IsChildOf(root) || go.scene != root.gameObject.scene ||
                EditorUtility.IsPersistent(go) || !go.GetComponent<MeshRenderer>() ||
                go.GetComponent<SkinnedMeshRenderer>() || OwnMesh(go) != owned ||
                !LabelMatches(link, 0, owned.name, path)) return false;
            // A fresh connection has no in-memory record yet. A conflicting
            // record, however, means this slot cannot be treated as a replay.
            if (appliedMeshes.TryGetValue(link.Id, out var applied) && applied != owned) return false;
            string guid = link.MeshAssetGuid(0);
            if (EditorPrefs.HasKey(MeshKey(guid) + ".repair")) return false;
            var row = ReadMesh(guid);
            if (row == null || row.owner != link.Id || row.level != 0 || row.Path != path ||
                row.committed || row.pinned || !string.IsNullOrEmpty(row.restoringGuid) ||
                !string.IsNullOrEmpty(row.package)) return false;
            return LocalMeshOwnersMatch(row, go, owned, false, false) &&
                NativeInventory().Exists(entry => entry.guid == guid && !entry.superseded);
        }

        // Compare the final Unity buffers, not the input GLB. This covers all
        // vertex streams, including seams, UV2, colors and skin attributes.
        static bool SameStoredGeometry(Mesh a, Mesh b)
        {
            if (!a.isReadable || a.vertexCount != b.vertexCount || a.indexFormat != b.indexFormat ||
                a.subMeshCount != b.subMeshCount || a.vertexBufferCount != b.vertexBufferCount ||
                a.blendShapeCount != b.blendShapeCount || !a.bounds.Equals(b.bounds) ||
                !a.GetVertexAttributes().SequenceEqual(b.GetVertexAttributes()) ||
                !a.bindposes.SequenceEqual(b.bindposes)) return false;
            for (int i = 0; i < a.subMeshCount; i++)
                if (!a.GetSubMesh(i).Equals(b.GetSubMesh(i))) return false;
            using (var data = Mesh.AcquireReadOnlyMeshData(new[] { a, b }))
            {
                for (int s = 0; s < a.vertexBufferCount; ++s)
                {
                    var x = data[0].GetVertexData<uint>(s);
                    var y = data[1].GetVertexData<uint>(s);
                    if (x.Length != y.Length) return false;
                    for (int i = 0; i < x.Length; ++i) if (x[i] != y[i]) return false;
                }
                var ia = data[0].GetIndexData<ushort>();
                var ib = data[1].GetIndexData<ushort>();
                if (ia.Length != ib.Length) return false;
                for (int i = 0; i < ia.Length; ++i) if (ia[i] != ib[i]) return false;
            }
            if (a.HasVertexAttribute(UnityEngine.Rendering.VertexAttribute.BlendWeight))
            {
                // The vertex stream alone does not expose all skin influences.
                var ca = a.GetBonesPerVertex();
                var cb = b.GetBonesPerVertex();
                if (ca.Length != cb.Length) return false;
                for (int i = 0; i < ca.Length; ++i) if (ca[i] != cb[i]) return false;
                var wa = a.GetAllBoneWeights();
                var wb = b.GetAllBoneWeights();
                if (wa.Length != wb.Length) return false;
                for (int i = 0; i < wa.Length; ++i)
                    if (wa[i].boneIndex != wb[i].boneIndex || wa[i].weight != wb[i].weight) return false;
            }
            if (a.blendShapeCount == 0) return true;
            var p = new Vector3[a.vertexCount];
            var n = new Vector3[a.vertexCount];
            var t = new Vector3[a.vertexCount];
            var q = new Vector3[a.vertexCount];
            var m = new Vector3[a.vertexCount];
            var u = new Vector3[a.vertexCount];
            for (int i = 0; i < a.blendShapeCount; ++i)
            {
                if (a.GetBlendShapeName(i) != b.GetBlendShapeName(i) ||
                    a.GetBlendShapeFrameCount(i) != b.GetBlendShapeFrameCount(i)) return false;
                for (int f = 0; f < a.GetBlendShapeFrameCount(i); ++f)
                {
                    if (a.GetBlendShapeFrameWeight(i, f) != b.GetBlendShapeFrameWeight(i, f)) return false;
                    a.GetBlendShapeFrameVertices(i, f, p, n, t);
                    b.GetBlendShapeFrameVertices(i, f, q, m, u);
                    if (!p.SequenceEqual(q) || !n.SequenceEqual(m) || !t.SequenceEqual(u)) return false;
                }
            }
            return true;
        }
    }
}
