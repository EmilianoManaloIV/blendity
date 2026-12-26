// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.Collections.Generic;
using System.IO;
using UnityEditor;
using UnityEngine;
using UnityEngine.SceneManagement;

namespace Blendity.LiveLink
{
    public sealed partial class LiveLinkApplier
    {
        [Serializable]
        sealed class NativeMesh
        {
            public long owner, since;
            public bool committed, pinned, superseded;
            public int level;
            public string guid, token, data, meta, retired, package, scope;
            public string Path => MeshFolder + "/Mesh " + owner + " LOD " + level + " " + token + ".asset";
            public string Bundle => System.IO.Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
                "Blendity", "UnityRecovery", Hash128.Compute(scope).ToString(), guid + ".recovery");
        }

        string IndexKey => journal + "nativeMeshes";
        string MeshKey(string guid) => journal + "mesh." + guid;
        string Authority => journal + "expire." + days;
        readonly List<NativeMesh> available = new List<NativeMesh>();

        NativeMesh ReadMesh(string guid)
        {
            if (!Guid.TryParseExact(guid, "N", out _)) return null;
            var row = JsonUtility.FromJson<NativeMesh>(EditorPrefs.GetString(MeshKey(guid), ""));
            if (row == null || row.guid != guid || row.scope != journal || row.owner <= 0 ||
                row.level < 0 || row.level >= MaxLevels || !Guid.TryParseExact(row.token, "N", out _)) return null;
            return row;
        }

        void SaveMesh(NativeMesh row)
        {
            string json = JsonUtility.ToJson(row);
            EditorPrefs.SetString(MeshKey(row.guid), json);
            if (EditorPrefs.GetString(MeshKey(row.guid)) != json) throw new IOException("Unity catalog write failed.");
        }

        List<NativeMesh> NativeInventory()
        {
            string index = EditorPrefs.GetString(IndexKey, "");
            var result = new List<NativeMesh>();
            if (index.Length == 0) return result;
            var ids = index.Split(',');
            if (new HashSet<string>(ids).Count != ids.Length) throw new IOException("Duplicate Unity mesh.");
            var slots = new HashSet<(long, int)>();
            foreach (string guid in ids)
            {
                var row = ReadMesh(guid) ?? throw new IOException("Incomplete Unity catalog.");
                if (!DigestValid(row.data) || !DigestValid(row.meta) ||
                    (!string.IsNullOrEmpty(row.package) && (!DigestValid(row.package) || row.since <= 0)) ||
                    (!row.superseded && !slots.Add((row.owner, row.level)))) throw new IOException("Conflicting Unity catalog entry.");
                result.Add(row);
            }
            return result;
        }

        static bool DigestValid(string value) => value != null && value.Length == 64 &&
            Array.TrueForAll(value.ToCharArray(), Uri.IsHexDigit);

        void RegisterMesh(NativeMesh row, string guid)
        {
            row.guid = guid;
            row.data = RecoveryBundle.Digest(row.Path);
            row.meta = RecoveryBundle.Digest(row.Path + ".meta");
            if (EditorPrefs.HasKey(MeshKey(guid))) throw new IOException("Duplicate generated mesh.");
            // A new generated slot after a local removal never authorizes deleting its predecessor.
            foreach (var previous in NativeInventory())
                if (!previous.superseded && previous.owner == row.owner && previous.level == row.level)
                {
                    previous.superseded = true;
                    SaveMesh(previous);
                }
            SaveMesh(row);
            string index = EditorPrefs.GetString(IndexKey, "");
            EditorPrefs.SetString(IndexKey, index.Length == 0 ? guid : index + "," + guid);
        }

        void RecordRoot(long id, ulong revision, string op)
        {
            foreach (var row in NativeInventory())
            {
                if (row.owner != id || row.pinned || row.superseded) continue;
                row.retired = op == "delete" ? revision.ToString() : "";
                SaveMesh(row);
            }
        }

        bool Retired(NativeMesh row)
        {
            string key = journal + row.owner + ".";
            return Current() && LiveLinkClient.Drained(this) && !row.pinned && !row.superseded && !participants.Contains(row.owner) && !Unlinked(row.owner) &&
                !string.IsNullOrEmpty(row.retired) && SyncScope.Number(row.retired) < SyncScope.Number(catalogRevision) &&
                EditorPrefs.GetString(key + "root") == row.retired + "/delete/root" &&
                EditorPrefs.GetString(key + "max") == row.retired &&
                EditorPrefs.GetString(MeshKey(row.guid)) == JsonUtility.ToJson(row);
        }

        // A paired write must still target the original slot, not a replacement
        // assigned to the renderer, a duplicated link or a saved scene copy.
        bool CanUpdate(NativeMesh row, GameObject go, Mesh mesh)
        {
            if (row == null || row.superseded || !mesh || !Imported(row) || !string.IsNullOrEmpty(row.package) && !row.pinned ||
                row.level == 0 && OwnMesh(go) != mesh || !string.IsNullOrEmpty(row.retired)) return false;
            foreach (var link in Resources.FindObjectsOfTypeAll<BlendityLink>())
                for (int i = 0; i < MaxLevels; ++i)
                    if (link.MeshAssetGuid(i) == row.guid && (link.gameObject != go || row.level != i)) return false;
            GameObject target = go;
            if (row.level > 0)
            {
                var part = Part(go, BlendityPart.Level, row.level);
                if (!part || !part.TryGetComponent<MeshFilter>(out var lod) || lod.sharedMesh != mesh) return false;
                target = part.gameObject;
            }
            foreach (var filter in Resources.FindObjectsOfTypeAll<MeshFilter>())
                if (filter.sharedMesh == mesh && filter.gameObject != target) return false;
            foreach (var skin in Resources.FindObjectsOfTypeAll<SkinnedMeshRenderer>())
                if (skin.sharedMesh == mesh && (row.level != 0 || skin.gameObject != go)) return false;
            foreach (var collider in Resources.FindObjectsOfTypeAll<MeshCollider>())
                if (collider.sharedMesh == mesh && (row.level != 0 ||
                    !collider.TryGetComponent<BlendityPart>(out var marker) || marker.Role != BlendityPart.ColliderRole ||
                    marker.GeneratedCollider != collider || !collider.transform.parent ||
                    collider.transform.parent != ColliderGroup(go.transform))) return false;
            foreach (string path in AssetDatabase.GetAllAssetPaths())
                if (path != row.Path && path != go.scene.path && !AssetDatabase.IsValidFolder(path) &&
                    Array.IndexOf(AssetDatabase.GetDependencies(path, false), row.Path) >= 0) return false;
            return true;
        }

        void PersistChange(NativeMesh row, Mesh mesh)
        {
            if (row == null) { MeshChanged(mesh); return; }
            EditorUtility.SetDirty(mesh);
            AssetDatabase.SaveAssetIfDirty(mesh);
            row.data = RecoveryBundle.Digest(row.Path);
            SaveMesh(row);
        }

        // Built-in script metadata and 2D pixel data have no mesh reference slot.
        // Do not infer that from a resource name, a base class or a path alone.
        static bool IsDefaultLeaf(UnityEngine.Object obj)
        {
            var type = obj.GetType();
            return (type == typeof(MonoScript) || type == typeof(Texture2D)) &&
                obj.hideFlags == HideFlags.HideAndDontSave &&
                string.Equals(AssetDatabase.GetAssetPath(obj), "Library/unity default resources", StringComparison.Ordinal);
        }

        static bool Unused(NativeMesh row)
        {
            // Never rely on the receiver's current object dictionary for offline references.
            RecoveryBundle.CheckPath(row.Path);
            RecoveryBundle.CheckPath(row.Path + ".meta");
            if (EditorSettings.serializationMode != SerializationMode.ForceText ||
                SceneManager.sceneCount != 1 || SceneManager.GetActiveScene().isDirty ||
                UnityEditor.SceneManagement.PrefabStageUtility.GetCurrentPrefabStage() != null) return false;
            foreach (var link in Resources.FindObjectsOfTypeAll<BlendityLink>())
                for (int i = 0; i < MaxLevels; ++i)
                    if (link.MeshAssetGuid(i) == row.guid) return false;
            var mesh = AssetDatabase.LoadMainAssetAtPath(row.Path) as Mesh;
            if (mesh && (EditorUtility.IsDirty(mesh) || AssetDatabase.LoadAllAssetsAtPath(row.Path).Length != 1 ||
                Array.IndexOf(EditorUtility.CollectDependencies(SceneManager.GetActiveScene().GetRootGameObjects()), mesh) >= 0))
                return false;
            foreach (var obj in Resources.FindObjectsOfTypeAll<UnityEngine.Object>())
                if (obj && EditorUtility.IsPersistent(obj) && EditorUtility.IsDirty(obj) &&
                    !IsDefaultLeaf(obj)) return false;
            foreach (string path in AssetDatabase.GetAllAssetPaths())
            {
                if (path == row.Path || AssetDatabase.IsValidFolder(path) ||
                    !(path.StartsWith("Assets/", StringComparison.Ordinal) || path.StartsWith("Packages/", StringComparison.Ordinal))) continue;
                if (Array.IndexOf(AssetDatabase.GetDependencies(path, false), row.Path) >= 0) return false;
                // Missing GUIDs can disappear from GetDependencies after recovery.
                if (!path.StartsWith("Assets/", StringComparison.Ordinal)) continue;
                switch (Path.GetExtension(path).ToLowerInvariant())
                {
                    case ".unity": case ".prefab": case ".asset": case ".mat": case ".anim": case ".controller":
                        RecoveryBundle.CheckPath(path);
                        using (var reader = File.OpenText(path))
                        {
                            string line = reader.ReadLine();
                            if (line == null || !line.StartsWith("%YAML", StringComparison.Ordinal)) return false;
                            while ((line = reader.ReadLine()) != null)
                                if (line.IndexOf(row.guid, StringComparison.OrdinalIgnoreCase) >= 0) return false;
                        }
                        break;
                }
            }
            return true;
        }

        bool Imported(NativeMesh row)
        {
            return AssetDatabase.GUIDToAssetPath(row.guid) == row.Path &&
                AssetDatabase.AssetPathToGUID(row.Path) == row.guid &&
                AssetDatabase.LoadMainAssetAtPath(row.Path) is Mesh mesh && !meshStale.ContainsKey(mesh) &&
                !EditorUtility.IsDirty(mesh) && RecoveryBundle.Same(row.Path, row.data, row.meta);
        }

        static bool Vacant(NativeMesh row)
        {
            return !File.Exists(row.Path) && !File.Exists(row.Path + ".meta") &&
                string.IsNullOrEmpty(AssetDatabase.GUIDToAssetPath(row.guid)) &&
                string.IsNullOrEmpty(AssetDatabase.AssetPathToGUID(row.Path, AssetPathToGUIDOptions.OnlyExistingAssets));
        }

        double nextMaintenance;

        void MaintainRecovery()
        {
            if (!Current() || !LiveLinkClient.Drained(this)) return;
            nextMaintenance = EditorApplication.timeSinceStartup + 3600;
            available.Clear();
            long now = DateTimeOffset.UtcNow.ToUnixTimeSeconds();
            foreach (var row in NativeInventory())
            {
                try
                {
                    if (!LiveLinkClient.Drained(this)) { nextMaintenance = 0; return; }
                    if (row.pinned) continue;
                    if (!string.IsNullOrEmpty(row.package))
                    {
                        if (!File.Exists(row.Bundle) || RecoveryBundle.Digest(row.Bundle) != row.package) continue;
                        available.Add(row);
                        if (!row.committed && Imported(row) && Retired(row))
                        {
                            CommitRecovery(row);
                            continue;
                        }
                        if (row.committed && Vacant(row) && Retired(row) && EditorPrefs.GetBool(Authority, false) &&
                            RecoveryBundle.Expire(row.Bundle, row.package, row.since, now, days,
                                () => Unused(row) && Vacant(row) && Retired(row) && EditorPrefs.GetBool(Authority, false),
                                () => Retired(row) && EditorPrefs.GetBool(Authority, false)))
                        {
                            available.Remove(row);
                            row.package = "";
                            SaveMesh(row);
                        }
                        continue;
                    }
                    if (!Retired(row) || row.since != 0 || !Imported(row) || !Unused(row)) continue;
                    row.package = RecoveryBundle.Pack(row.Path, row.Bundle, row.data, row.meta);
                    row.since = now;
                    SaveMesh(row);
                    available.Add(row);
                    CommitRecovery(row);
                }
                catch (Exception error) { Debug.LogWarning("Blendity retained uncertain Unity data. " + error.Message); }
            }
        }

        void CommitRecovery(NativeMesh row)
        {
            if (Unused(row) && RecoveryBundle.Digest(row.Bundle) == row.package &&
                Imported(row) && Retired(row) && AssetDatabase.DeleteAsset(row.Path) && Vacant(row))
            {
                row.committed = true;
                row.since = DateTimeOffset.UtcNow.ToUnixTimeSeconds();
                SaveMesh(row);
            }
            else if (!LiveLinkClient.Drained(this)) nextMaintenance = 0;
        }

        void RestoreNative(NativeMesh row)
        {
            if (!Current() || EditorPrefs.GetString(MeshKey(row.guid)) != JsonUtility.ToJson(row)) return;
            if (!File.Exists(row.Path) && string.IsNullOrEmpty(AssetDatabase.GUIDToAssetPath(row.guid)))
            {
                AssetDatabase.DisallowAutoRefresh();
                try { RecoveryBundle.Restore(row.Path, row.Bundle, row.package, row.data, row.meta); }
                finally { AssetDatabase.AllowAutoRefresh(); }
                AssetDatabase.ImportAsset(row.Path, ImportAssetOptions.ForceSynchronousImport);
            }
            if (!Imported(row) || !Current() || RecoveryBundle.Digest(row.Bundle) != row.package)
                throw new IOException("Restore conflict. The recovery copy was retained.");
            // The restored native file is pinned against subsequent automatic retirement.
            row.pinned = true;
            row.retired = "";
            SaveMesh(row);
            available.Remove(row);
        }

        void RecoverySettings()
        {
            bool enabled = EditorPrefs.GetBool(Authority, false);
            bool next = EditorGUILayout.Toggle("Expire after " + days + " days", enabled);
            if (next != enabled && (!next || EditorUtility.DisplayDialog("Enable permanent expiry?",
                "Permanently remove unused recovered meshes for " + scope.Pair + " after " + days +
                " days. Change the project retention period in Blendity.", "Enable", "Cancel")))
                EditorPrefs.SetBool(Authority, next);
            if (GUILayout.Button("Recheck unused Unity meshes")) MaintainRecovery();
            foreach (var row in available)
                if (GUILayout.Button("Restore mesh " + row.owner + " LOD " + row.level))
                {
                    try { RestoreNative(row); }
                    catch (Exception error) { Debug.LogWarning(error.Message); }
                    break;
                }
        }
    }
}
