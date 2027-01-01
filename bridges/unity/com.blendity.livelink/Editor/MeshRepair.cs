// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.Collections.Generic;
using System.IO;
using UnityEditor;
using UnityEngine;

namespace Blendity.LiveLink
{
    public sealed partial class LiveLinkApplier
    {
        sealed class MeshIncident
        {
            internal string Project, Label, Details, State;
            internal bool Waiting;
        }

        // A failed slot must survive a socket reconnect without disconnecting
        // the transport or suppressing the next object's frame.
        static readonly Dictionary<(string, long, int), MeshIncident> incidents =
            new Dictionary<(string, long, int), MeshIncident>();
        bool forceRepair, showRecoveryDetails;

        static Mesh BoundMesh(BlendityLink link, int level)
        {
            if (level == 0) return OwnMesh(link.gameObject);
            var filter = PlacementFilter(link.gameObject, level);
            return filter ? filter.sharedMesh : null;
        }

        string RepairState(BlendityLink link, int level)
        {
            var mesh = BoundMesh(link, level);
            string guid = link.MeshAssetGuid(level);
            var path = string.IsNullOrEmpty(guid) ? "" : AssetDatabase.GUIDToAssetPath(guid);
            if (string.IsNullOrEmpty(path)) path = ReadMesh(guid)?.Path;
            string stamp = string.IsNullOrEmpty(path) ? "" :
                File.GetLastWriteTimeUtc(path).Ticks + "/" + File.GetLastWriteTimeUtc(path + ".meta").Ticks;
            return guid + "/" + path + "/" + stamp + "/" + (mesh ? mesh.GetInstanceID() + "/" +
                EditorUtility.GetDirtyCount(mesh) : "missing") + "/" + link.LastSourceLabel;
        }

        void RememberRepair(BlendityLink link, int level, string message, bool waiting)
        {
            if (level == 0 && !waiting) SkipBase(link.Id);
            incidents[(journal, link.Id, level)] = new MeshIncident {
                Project = journal, Label = link.name, Details = message + " (object " + link.Id +
                    ", LOD " + level + ", GUID " + link.MeshAssetGuid(level) + ")",
                State = RepairState(link, level), Waiting = waiting
            };
        }

        internal void ApplyIncoming(LiveLinkMessage m)
        {
            if (scope == null || (m.Type != "mesh" && m.Type != "lodmesh") ||
                !Objects.TryGetValue(m.Json.GetId("id"), out var go) || !go ||
                !go.TryGetComponent<BlendityLink>(out var link) || link.ProjectScope != journal)
            {
                Apply(m);
                return;
            }
            int level = m.Type == "mesh" ? 0 : (int)m.Json.GetNumber("level");
            var key = (journal, link.Id, level);
            if (incidents.TryGetValue(key, out var issue) && !issue.Waiting &&
                issue.State == RepairState(link, level) && !m.Json.ContainsKey("revision126"))
            {
                if (level == 0) SkipBase(link.Id);
                return;
            }
            try
            {
                Apply(m);
                if (!incidents.ContainsKey(key)) return;
                var bound = BoundMesh(link, level);
                if (!bound) return;
                string guid = AssetDatabase.AssetPathToGUID(AssetDatabase.GetAssetPath(bound));
                if (guid == link.MeshAssetGuid(level) || link.FollowsMesh(level, guid)) incidents.Remove(key);
            }
            catch (Exception error) when (error is InvalidOperationException || error is IOException ||
                error is UnauthorizedAccessException || error is MissingReferenceException)
            {
                RememberRepair(link, level, error.Message, false);
            }
        }

        bool NeedsMeshRepair(BlendityLink link)
        {
            if (!link || link.MeshFrozen || link.ArchivedByLink || link.Kind != "mesh") return false;
            for (int level = 0; level < MaxLevels; ++level)
            {
                var key = (journal, link.Id, level);
                if (incidents.TryGetValue(key, out var incident))
                {
                    if (incident.State == RepairState(link, level)) continue;
                    incidents.Remove(key);
                }
                else if (string.IsNullOrEmpty(link.MeshAssetGuid(level)) || BoundMesh(link, level) ||
                    level > 0 && !PlacementFilter(link.gameObject, level)) continue;
                RememberRepair(link, level, "Waiting for a complete source mesh from Blendity.", true);
                return true;
            }
            return false;
        }

        internal void RetryMeshRepair()
        {
            foreach (var key in new List<(string, long, int)>(incidents.Keys))
                if (key.Item1 == journal) incidents.Remove(key);
            forceRepair = true;
        }

        internal void ShowMeshRepair()
        {
            var active = new List<MeshIncident>();
            foreach (var issue in incidents.Values)
                if (issue.Project == journal) active.Add(issue);
            if (active.Count == 0) return;
            var first = active[0];
            string subject = first.Label + (active.Count == 1 ? "" : " and " + (active.Count - 1) + " more");
            EditorGUILayout.HelpBox(subject + (first.Waiting ? " - Waiting for Blendity mesh data." :
                " - Review the mesh assignment and local edits, then retry."),
                first.Waiting ? MessageType.Info : MessageType.Warning);
            showRecoveryDetails = EditorGUILayout.Foldout(showRecoveryDetails, "Mesh recovery details");
            if (showRecoveryDetails)
                foreach (var issue in active) EditorGUILayout.LabelField(issue.Label + ": " + issue.Details,
                    EditorStyles.wordWrappedLabel);
            if (GUILayout.Button("Retry mesh sync")) RetryMeshRepair();
        }

        // Unity rewrites m_Name when moving a text asset. Only accept that
        // precise rewrite if reconstructing the prior line matches every byte.
        static string SerializedName(string path)
        {
            using (var input = File.OpenText(path))
            {
                if (input.Peek() != '%') return null;
                for (int i = 0; i < 16; ++i)
                {
                    string line = input.ReadLine();
                    if (line == null) break;
                    if (line.StartsWith("  m_Name: ", StringComparison.Ordinal)) return line;
                }
            }
            return null;
        }

        static bool OnlyNameChanged(NativeMesh row, string path, Mesh mesh)
        {
            if (string.IsNullOrEmpty(row.nameLine) || mesh.name != Path.GetFileNameWithoutExtension(path) ||
                RecoveryBundle.Digest(path + ".meta") != row.meta) return false;
            string line = SerializedName(path);
            if (line == null || line == row.nameLine) return false;
            using (var input = File.OpenRead(path))
            using (var hash = System.Security.Cryptography.SHA256.Create())
            {
                var buffer = new byte[16384];
                int count = input.Read(buffer, 0, buffer.Length);
                var utf8 = System.Text.Encoding.UTF8;
                string header = utf8.GetString(buffer, 0, count);
                int start = header.IndexOf("\n" + line + "\n", StringComparison.Ordinal);
                if (start < 0) return false;
                int offset = utf8.GetByteCount(header.Substring(0, start + 1));
                hash.TransformBlock(buffer, 0, offset, null, 0);
                var prior = utf8.GetBytes(row.nameLine);
                hash.TransformBlock(prior, 0, prior.Length, null, 0);
                input.Position = offset + utf8.GetByteCount(line);
                while ((count = input.Read(buffer, 0, buffer.Length)) > 0)
                    hash.TransformBlock(buffer, 0, count, null, 0);
                hash.TransformFinalBlock(Array.Empty<byte>(), 0, 0);
                return BitConverter.ToString(hash.Hash).Replace("-", "") == row.data;
            }
        }

        Mesh RecoverSlot(BlendityLink link, int level, Mesh owned, Mesh incoming)
        {
            string guid = link.MeshAssetGuid(level);
            var filter = PlacementFilter(link.gameObject, level);
            var skin = level == 0 ? link.GetComponent<SkinnedMeshRenderer>() : null;
            var current = filter ? filter.sharedMesh : skin ? skin.sharedMesh : null;
            string path = AssetDatabase.GUIDToAssetPath(guid);
            if (owned && owned == current && File.Exists(path) && !(skin && filter) &&
                !EditorPrefs.HasKey(MeshKey(guid) + ".repair")) return owned;

            var row = ReadMesh(guid);
            var catalog = NativeInventory();
            if (row == null || row.owner != link.Id || row.level != level ||
                !string.IsNullOrEmpty(row.package) || !string.IsNullOrEmpty(row.retired) ||
                !participants.Contains(link.Id) || Unlinked(link.Id) || Deleted(link.Id) ||
                link.ProjectScope != journal || !catalog.Exists(x => x.guid == guid) ||
                (!filter && !skin) || (filter && skin) || current && current != owned)
                throw new InvalidOperationException("Review Unity mesh ownership or local assignments.");

            // Unity may reload the saved scene before our new GUID was saved
            // on its components. Recognize only the same slot's unique token.
            var active = catalog.Find(x => x.owner == link.Id && x.level == level && !x.superseded);
            if (row.superseded && active != null)
            {
                if (active.Path != row.Path || !Imported(active) || owned || current)
                    throw new InvalidOperationException("Review the previous Unity mesh binding.");
                path = active.Path;
                owned = AssetDatabase.LoadMainAssetAtPath(path) as Mesh;
            }
            var targets = new List<BlendityLink>();
            foreach (var other in Resources.FindObjectsOfTypeAll<BlendityLink>())
            {
                for (int i = 0; i < MaxLevels; ++i)
                    if (other.MeshAssetGuid(i) == guid && (other != link || i != level))
                        throw new InvalidOperationException("Review duplicate Unity mesh ownership.");
                if (!other.FollowsMesh(level, guid)) continue;
                var placement = PlacementFilter(other.gameObject, level);
                if (placement && Follows(placement.gameObject, row) &&
                    (!placement.sharedMesh || placement.sharedMesh == owned)) targets.Add(other);
            }
            targets.Add(link);
            bool pending = EditorPrefs.HasKey(MeshKey(guid) + ".repair");
            if (owned && File.Exists(path) && (!pending || row.superseded && active != null))
            {
                if (active == null || !CanUpdate(active, link.gameObject, owned, true))
                    throw new InvalidOperationException("Review changes to the original Unity mesh.");
            }
            else
            {
                if (row.superseded && !pending || owned && EditorUtility.IsDirty(owned) ||
                    !string.IsNullOrEmpty(path) && path != row.Path)
                    throw new InvalidOperationException("Review the moved or edited Unity mesh.");
                owned = Regenerate(row, incoming, Path.GetFileNameWithoutExtension(row.Path));
            }
            foreach (var target in targets) BindRecovered(target, link, level, owned);
            if (pending) EditorPrefs.DeleteKey(MeshKey(guid) + ".repair");
            return owned;
        }

        void BindRecovered(BlendityLink target, BlendityLink owner, int level, Mesh mesh)
        {
            string guid = AssetDatabase.AssetPathToGUID(AssetDatabase.GetAssetPath(mesh));
            if (target == owner) target.SetMeshAssetGuid(level, guid);
            else target.SetBorrowedMesh(level, guid, null);
            var filter = PlacementFilter(target.gameObject, level);
            if (filter)
            {
                filter.sharedMesh = mesh;
                PrefabUtility.RecordPrefabInstancePropertyModifications(filter);
            }
            else
            {
                var skin = target.GetComponent<SkinnedMeshRenderer>();
                skin.sharedMesh = mesh;
                PrefabUtility.RecordPrefabInstancePropertyModifications(skin);
            }
            SavePlacement(target);
            if (level != 0) return;
            appliedMeshes[target.Id] = mesh;
            var group = ColliderGroup(target.transform);
            if (!group || group.parent != target.transform) return;
            foreach (var part in group.GetComponentsInChildren<BlendityPart>(true))
            {
                if (part.transform.parent != group || part.Role != BlendityPart.ColliderRole ||
                    part.GeneratedHull || !(part.GeneratedCollider is MeshCollider collider) || collider.sharedMesh ||
                    collider.gameObject != part.gameObject) continue;
                collider.sharedMesh = mesh;
                PrefabUtility.RecordPrefabInstancePropertyModifications(collider);
            }
        }

        Mesh Regenerate(NativeMesh row, Mesh incoming, string label)
        {
            string path = row.Path;
            RecoveryBundle.CheckPath(path);
            string pending = MeshKey(row.guid) + ".repair";
            var digest = EditorPrefs.GetString(pending, "");
            bool resume = File.Exists(path) && DigestValid(digest) && RecoveryBundle.Digest(path) == digest;
            if (!resume)
            {
                if (File.Exists(path) || Directory.Exists(path) ||
                    File.Exists(path + ".meta") && RecoveryBundle.Digest(path + ".meta") != row.meta)
                    throw new InvalidOperationException("Review the occupied Unity mesh path.");
                EnsureAssetFolder("Assets", "Blendity Live Link");
                EnsureAssetFolder("Assets/Blendity Live Link", "Meshes");
                if (row.nested) EnsureAssetFolder(MeshFolder, row.token);
                string temp = FileUtil.GetUniqueTempPathInProject();
                try
                {
                    incoming.name = label;
                    UnityEditorInternal.InternalEditorUtility.SaveToSerializedFileAndForget(
                        new UnityEngine.Object[] { incoming }, temp, true);
                    // Journal the exact bytes before publication. A restart after
                    // the copy can only resume our own file, never an artist edit.
                    digest = RecoveryBundle.Digest(temp);
                    EditorPrefs.SetString(pending, digest);
                    if (EditorPrefs.GetString(pending) != digest) throw new IOException("Unity recovery journal unavailable.");
                    File.Move(temp, path);
                }
                finally { File.Delete(temp); }
            }
            AssetDatabase.ImportAsset(path, ImportAssetOptions.ForceUpdate | ImportAssetOptions.ForceSynchronousImport);
            var result = AssetDatabase.LoadMainAssetAtPath(path) as Mesh;
            string guid = AssetDatabase.AssetPathToGUID(path);
            if (!result || !Guid.TryParseExact(guid, "N", out _) || !SameStoredGeometry(result, incoming) ||
                result.name != label || RecoveryBundle.Digest(path) != digest)
                throw new IOException("Check the regenerated mesh import.");
            if (guid == row.guid)
            {
                row.data = digest;
                row.nameLine = SerializedName(path);
                row.meta = RecoveryBundle.Digest(path + ".meta");
                SaveMesh(row);
            }
            else
            {
                var fresh = new NativeMesh { owner = row.owner, level = row.level, scope = journal,
                    token = row.token, pathOwner = row.pathOwner, fileStem = row.fileStem, nested = row.nested };
                if (EditorPrefs.HasKey(MeshKey(guid)))
                {
                    var staged = ReadMesh(guid);
                    if (!row.superseded || staged == null || staged.owner != row.owner ||
                        staged.level != row.level || staged.Path != path || staged.data != digest ||
                        !Imported(staged) || NativeInventory().Exists(x => x.guid == guid))
                        throw new IOException("Review the conflicting Unity mesh catalog.");
                    EditorPrefs.SetString(IndexKey, EditorPrefs.GetString(IndexKey) + "," + guid);
                }
                else RegisterMesh(fresh, guid);
                if (!NativeInventory().Exists(x => x.guid == guid))
                    throw new IOException("Check the Unity mesh catalog write.");
            }
            EditorPrefs.DeleteKey(pending);
            return result;
        }
    }
}
