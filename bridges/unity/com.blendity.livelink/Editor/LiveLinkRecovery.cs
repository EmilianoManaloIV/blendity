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
            [NonSerialized] public bool cleanupDeferred;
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

        // Only editor-owned shader and texture resources. Never trust a name,
        // a negative instance ID, a general hide flag or an arbitrary package.
        static bool BuiltInResource(UnityEngine.Object obj)
        {
            if (obj.GetType() == typeof(Shader) && obj.hideFlags == HideFlags.NotEditable)
                return AssetDatabase.GetAssetPath(obj) == "Resources/unity_builtin_extra";
            return obj.GetType() == typeof(Texture2D) && obj.hideFlags == HideFlags.HideAndDontSave &&
                AssetDatabase.GetAssetPath(obj) == "Library/unity editor resources";
        }

        // Called only for dirty persistent objects outside the original default
        // leaves. Null means this resource cannot account for a mesh reference.
        static string DirtyReason(UnityEngine.Object obj)
        {
            bool resource = BuiltInResource(obj);
            if (!resource)
            {
                const string script = "Runtime/EventSystem/EventSystem.cs";
                const string path = "Packages/com.unity.ugui/" + script;
                if (obj.GetType() != typeof(MonoScript) || obj.hideFlags != HideFlags.None ||
                    AssetDatabase.GetAssetPath(obj) != path) return "dirty persistent";
                var package = UnityEditor.PackageManager.PackageInfo.FindForAssetPath(path);
                if (package == null || package.source != UnityEditor.PackageManager.PackageSource.BuiltIn ||
                    package.name != "com.unity.ugui" || package.version != "1.0.0" ||
                    string.IsNullOrEmpty(package.resolvedPath) || !Path.IsPathRooted(package.resolvedPath))
                    return "unverified uGUI origin";
                if (AssetDatabase.LoadMainAssetAtPath(path) != obj ||
                    AssetDatabase.AssetPathToGUID(path) != "76c392e42b5098c458856cdf6ecaaaa1")
                    return "unverified EventSystem identity";
                var importer = AssetImporter.GetAtPath(path) as MonoImporter;
                if (!importer || EditorUtility.IsDirty(importer)) return "uncertain EventSystem importer";
                // Pinned Unity 2022.3.22f1 built-in source and empty defaultReferences
                // metadata. A different release or any local change stays protected.
                string source = Path.Combine(package.resolvedPath, script);
                if (RecoveryBundle.Digest(source) != "EA30343EDCFFD30F9CF3B8828A209CB5B2BC5EEA07775394CB316F1D372847CB" ||
                    RecoveryBundle.Digest(source + ".meta") != "413C933162AA0D1D06D41C78EDDDFE4139108B4A100FE947B5579FCCF13E8557")
                    return "changed EventSystem source or metadata";
            }
            // A loaded reference takes precedence over a known resource identity.
            foreach (var dependency in EditorUtility.CollectDependencies(new[] { obj }))
            {
                if (!dependency) return "unknown resource dependency";
                if (dependency == obj) continue;
                if (!resource || !EditorUtility.IsPersistent(dependency) ||
                    !(IsDefaultLeaf(dependency) || BuiltInResource(dependency))) return "resource dependency";
            }
            return null;
        }

        static bool Unused(NativeMesh row, Action<string, UnityEngine.Object> observe = null)
        {
            bool Reject(string reason, UnityEngine.Object obj = null)
            {
                observe?.Invoke(reason, obj);
                return false;
            }

            // Never rely on the receiver's current object dictionary for offline references.
            RecoveryBundle.CheckPath(row.Path);
            RecoveryBundle.CheckPath(row.Path + ".meta");
            if (EditorSettings.serializationMode != SerializationMode.ForceText) return Reject("serialization");
            if (SceneManager.sceneCount != 1) return Reject("scene count");
            if (SceneManager.GetActiveScene().isDirty) return Reject("dirty scene");
            if (UnityEditor.SceneManagement.PrefabStageUtility.GetCurrentPrefabStage() != null) return Reject("prefab stage");
            foreach (var link in Resources.FindObjectsOfTypeAll<BlendityLink>())
                for (int i = 0; i < MaxLevels; ++i)
                    if (link.MeshAssetGuid(i) == row.guid) return Reject("loaded link level=" + i, link);
            var mesh = AssetDatabase.LoadMainAssetAtPath(row.Path) as Mesh;
            if (mesh)
            {
                if (EditorUtility.IsDirty(mesh)) return Reject("dirty mesh", mesh);
                if (AssetDatabase.LoadAllAssetsAtPath(row.Path).Length != 1) return Reject("asset count", mesh);
                if (Array.IndexOf(EditorUtility.CollectDependencies(SceneManager.GetActiveScene().GetRootGameObjects()), mesh) >= 0)
                    return Reject("scene dependency", mesh);
            }
            bool first = true;
            foreach (var obj in Resources.FindObjectsOfTypeAll<UnityEngine.Object>())
            {
                if (!obj || !EditorUtility.IsPersistent(obj) || !EditorUtility.IsDirty(obj) || IsDefaultLeaf(obj)) continue;
                if (first) observe?.Invoke("prior dirty candidate", obj);
                first = false;
                string reason = DirtyReason(obj);
                if (reason != null) return Reject(reason, obj);
            }
            foreach (string path in AssetDatabase.GetAllAssetPaths())
            {
                if (path == row.Path || AssetDatabase.IsValidFolder(path) ||
                    !(path.StartsWith("Assets/", StringComparison.Ordinal) || path.StartsWith("Packages/", StringComparison.Ordinal))) continue;
                if (Array.IndexOf(AssetDatabase.GetDependencies(path, false), row.Path) >= 0) return Reject("asset dependency " + path);
                // Missing GUIDs can disappear from GetDependencies after recovery.
                if (!path.StartsWith("Assets/", StringComparison.Ordinal)) continue;
                switch (Path.GetExtension(path).ToLowerInvariant())
                {
                    case ".unity": case ".prefab": case ".asset": case ".mat": case ".anim": case ".controller":
                        RecoveryBundle.CheckPath(path);
                        using (var reader = File.OpenText(path))
                        {
                            string line = reader.ReadLine();
                            if (line == null || !line.StartsWith("%YAML", StringComparison.Ordinal)) return Reject("non-YAML " + path);
                            while ((line = reader.ReadLine()) != null)
                                if (line.IndexOf(row.guid, StringComparison.OrdinalIgnoreCase) >= 0) return Reject("serialized GUID " + path);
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

        void MaintainRecovery(Action<NativeMesh, string, UnityEngine.Object> observe = null)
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
                            CommitRecovery(row, observe);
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

        void CommitRecovery(NativeMesh row, Action<NativeMesh, string, UnityEngine.Object> observe = null)
        {
            // Only an actual refusal permits offering Keep. Never infer it from a
            // failed deletion, an exception, or a second diagnostic scan.
            Action<string, UnityEngine.Object> report = null;
            if (observe != null) report = (reason, obj) => observe(row, reason, obj);
            row.cleanupDeferred = !Unused(row, report);
            if (!row.cleanupDeferred && RecoveryBundle.Digest(row.Bundle) == row.package &&
                Imported(row) && Retired(row) && AssetDatabase.DeleteAsset(row.Path) && Vacant(row))
            {
                row.committed = true;
                row.since = DateTimeOffset.UtcNow.ToUnixTimeSeconds();
                SaveMesh(row);
            }
            else if (!LiveLinkClient.Drained(this)) nextMaintenance = 0;
        }

        // Explicit alternative to deleting and recreating identical bytes. No
        // filesystem writes, imports, reference exemptions or expiry permission.
        void KeepOriginal(NativeMesh row)
        {
            if (!row.cleanupDeferred || row.committed || !available.Contains(row) ||
                !Imported(row) || RecoveryBundle.Digest(row.Bundle) != row.package || !Retired(row))
                throw new IOException("Original mesh changed. Recheck before keeping it.");
            // A future paired write must not reclaim an uncertain reference.
            row.superseded = true;
            PinNative(row);
        }

        // A failed commit with an intact original is never a restore. A crash
        // after deletion but before journaling can leave a genuinely vacant slot.
        bool CanRestore(NativeMesh row)
        {
            return !row.cleanupDeferred && (row.committed || (Retired(row) && Vacant(row)));
        }

        void RestoreNative(NativeMesh row)
        {
            if (!Current() || EditorPrefs.GetString(MeshKey(row.guid)) != JsonUtility.ToJson(row)) return;
            if (!CanRestore(row)) throw new IOException("Mesh recovery is uncertain. Recheck before restoring.");
            if (!row.committed || (!File.Exists(row.Path) && string.IsNullOrEmpty(AssetDatabase.GUIDToAssetPath(row.guid))))
            {
                AssetDatabase.DisallowAutoRefresh();
                try { RecoveryBundle.Restore(row.Path, row.Bundle, row.package, row.data, row.meta); }
                finally { AssetDatabase.AllowAutoRefresh(); }
                AssetDatabase.ImportAsset(row.Path, ImportAssetOptions.ForceSynchronousImport);
            }
            if (!Imported(row) || !Current() || RecoveryBundle.Digest(row.Bundle) != row.package)
                throw new IOException("Restore conflict. The recovery copy was retained.");
            PinNative(row);
        }

        void PinNative(NativeMesh row)
        {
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
                if ((row.cleanupDeferred || CanRestore(row)) &&
                    GUILayout.Button((row.cleanupDeferred ? "Keep original mesh " : "Restore mesh ") +
                    row.owner + " LOD " + row.level))
                {
                    try
                    {
                        if (row.cleanupDeferred) KeepOriginal(row);
                        else RestoreNative(row);
                    }
                    catch (Exception error) { Debug.LogWarning(error.Message); }
                    break;
                }
        }
    }
}
