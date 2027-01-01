// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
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
            // Old journals derive the original token path until the first verified sync.
            public long owner, since, pathOwner;
            public bool committed, pinned, superseded;
            [NonSerialized] public bool cleanupDeferred;
            public int level;
            public string guid, token, data, meta, retired, package, scope, nameLine, restoringGuid;
            public string fileStem;
            public bool nested;
            public string Path => !string.IsNullOrEmpty(fileStem) ? MeshFolder + "/" + (nested ? token + "/" : "") + fileStem + ".asset" :
                MeshFolder + "/Mesh " + (pathOwner == 0 ? owner : pathOwner) + " LOD " + level + " " + token + ".asset";
            public string Bundle => System.IO.Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
                "Blendity", "UnityRecovery", Hash128.Compute(scope).ToString(), guid + ".recovery");
        }

        string IndexKey => journal + "nativeMeshes";
        string ReplacementKey => journal + "meshReplacement";
        string MeshKey(string guid) => journal + "mesh." + guid;
        string Authority => journal + "expire." + days;
        readonly List<NativeMesh> available = new List<NativeMesh>();

        NativeMesh ReadMesh(string guid)
        {
            // A standalone ownership read hands a mutable row to recovery or
            // migration. End the registration run before that caller can rewrite it.
            registration = null;
            RecoverReplacement();
            return ReadMeshEntry(guid, out _);
        }

        NativeMesh ReadMeshEntry(string guid, out string json)
        {
            json = "";
            if (!Guid.TryParseExact(guid, "N", out _)) return null;
            json = EditorPrefs.GetString(MeshKey(guid), "");
            var row = JsonUtility.FromJson<NativeMesh>(json);
            return ValidMesh(row, guid) ? row : null;
        }

        bool ValidMesh(NativeMesh row, string guid)
        {
            if (row == null || row.guid != guid || row.scope != journal || row.owner <= 0 ||
                !string.IsNullOrEmpty(row.fileStem) && SafeMeshStem(row.fileStem) != row.fileStem ||
                row.level < 0 || row.level >= MaxLevels || !Guid.TryParseExact(row.token, "N", out _)) return false;
            return true;
        }

        void SaveMesh(NativeMesh row)
        {
            registration = null;
            WriteCatalogValue(MeshKey(row.guid), JsonUtility.ToJson(row));
        }

        static void WriteCatalogValue(string key, string value)
        {
            EditorPrefs.SetString(key, value);
            if (EditorPrefs.GetString(key) != value) throw new IOException("Unity catalog write failed.");
        }

        List<NativeMesh> NativeInventory()
        {
            registration = null;
            RecoverReplacement();
            return ReadInventory(EditorPrefs.GetString(IndexKey, ""));
        }

        List<NativeMesh> ReadInventory(string index, Registration lookup = null, NativeMesh original = null)
        {
            var result = new List<NativeMesh>();
            if (index.Length == 0) return result;
            var ids = index.Split(',');
            if (new HashSet<string>(ids).Count != ids.Length) throw new IOException("Duplicate Unity mesh.");
            var slots = new HashSet<(long, int)>();
            foreach (string guid in ids)
            {
                var row = ReadMeshEntry(guid, out string json) ?? throw new IOException("Incomplete Unity catalog.");
                if (original != null && guid == original.guid) row = original;
                if (!DigestValid(row.data) || !DigestValid(row.meta) ||
                    (!string.IsNullOrEmpty(row.package) && (!DigestValid(row.package) || row.since <= 0)) ||
                    (!row.superseded && !slots.Add((row.owner, row.level)))) throw new IOException("Conflicting Unity catalog entry.");
                lookup?.Add(row, json);
                result.Add(row);
            }
            return result;
        }

        static bool DigestValid(string value) => value != null && value.Length == 64 &&
            Array.TrueForAll(value.ToCharArray(), Uri.IsHexDigit);

        // One bounded record per journal. The index fingerprint avoids storing
        // a second copy of a potentially large catalog for every replacement.
        [Serializable]
        sealed class Replacement
        {
            public string scope, index, original, incoming, checksum;

            public string Encode()
            {
                checksum = "";
                checksum = Hash128.Compute(JsonUtility.ToJson(this)).ToString();
                return JsonUtility.ToJson(this);
            }
        }

        const int MaxReplacementLength = 16384;

        void ClearReplacement(string intent)
        {
            if (EditorPrefs.GetString(ReplacementKey) != intent)
                throw new IOException("Unity mesh replacement intent changed.");
            EditorPrefs.DeleteKey(ReplacementKey);
            if (EditorPrefs.HasKey(ReplacementKey)) throw new IOException("Unity mesh replacement cleanup failed.");
        }

        void RecoverReplacement()
        {
            if (string.IsNullOrEmpty(journal) || !EditorPrefs.HasKey(ReplacementKey)) return;
            registration = null;
            string intent = EditorPrefs.GetString(ReplacementKey);
            if (intent.Length == 0 || intent.Length > MaxReplacementLength)
                throw new IOException("Invalid Unity mesh replacement intent.");
            var pending = JsonUtility.FromJson<Replacement>(intent);
            if (pending == null || pending.scope != journal || pending.Encode() != intent ||
                string.IsNullOrEmpty(pending.original) || string.IsNullOrEmpty(pending.incoming))
                throw new IOException("Invalid Unity mesh replacement intent.");
            var old = JsonUtility.FromJson<NativeMesh>(pending.original);
            var incoming = JsonUtility.FromJson<NativeMesh>(pending.incoming);
            if (old == null || incoming == null || !Guid.TryParseExact(old.guid, "N", out _) ||
                !Guid.TryParseExact(incoming.guid, "N", out _) || !ValidMesh(old, old.guid) ||
                !ValidMesh(incoming, incoming.guid) || old.superseded || incoming.superseded ||
                old.guid == incoming.guid || old.owner != incoming.owner || old.level != incoming.level ||
                !DigestValid(incoming.data) || !DigestValid(incoming.meta) || JsonUtility.ToJson(incoming) != pending.incoming)
                throw new IOException("Invalid Unity mesh replacement rows.");

            string index = EditorPrefs.GetString(IndexKey, "");
            string suffix = "," + incoming.guid;
            bool published = index.EndsWith(suffix, StringComparison.Ordinal);
            string prior = published ? index.Substring(0, index.Length - suffix.Length) : index;
            string oldKey = MeshKey(old.guid), newKey = MeshKey(incoming.guid);
            string saved = EditorPrefs.GetString(oldKey);
            bool hasNew = EditorPrefs.HasKey(newKey);
            old.superseded = true;
            bool replaced = saved == JsonUtility.ToJson(old);
            old.superseded = false;
            bool oldMatches = replaced || saved == pending.original;
            bool newMatches = hasNew ? replaced && EditorPrefs.GetString(newKey) == pending.incoming : !published;
            if (Hash128.Compute(prior).ToString() != pending.index || !oldMatches || !newMatches)
                throw new IOException("Unity mesh replacement conflicts with catalog edits.");
            // Check the entire original inventory with the predecessor active
            // before restoring it. A published successor must also be unique.
            var rows = ReadInventory(prior, original: old);
            if (!rows.Exists(x => x.guid == old.guid) || rows.Exists(x => x.guid == incoming.guid))
                throw new IOException("Unity mesh replacement has inconsistent ownership.");
            if (published) ReadInventory(index);
            else
            {
                if (hasNew)
                {
                    if (EditorPrefs.GetString(newKey) != pending.incoming)
                        throw new IOException("Unity mesh replacement changed during recovery.");
                    EditorPrefs.DeleteKey(newKey);
                    if (EditorPrefs.HasKey(newKey)) throw new IOException("Unity mesh replacement cleanup failed.");
                }
                if (replaced)
                {
                    if (EditorPrefs.GetString(oldKey) != saved)
                        throw new IOException("Unity mesh predecessor changed during recovery.");
                    WriteCatalogValue(oldKey, pending.original);
                }
            }
            ClearReplacement(intent);
        }

        // Only consecutive registrations share this lookup. Recovery and cleanup
        // always read the complete inventory, including superseded records.
        sealed class Registration
        {
            public SyncScope scope;
            public string journal, session, index;
            public readonly Dictionary<string, string> rows = new Dictionary<string, string>();
            public readonly HashSet<(long, int)> slots = new HashSet<(long, int)>();

            public void Add(NativeMesh row, string json)
            {
                rows.Add(row.guid, json);
                if (!row.superseded) slots.Add((row.owner, row.level));
            }
        }

        Registration registration;

        Registration RegistrationFor(string index)
        {
            var lookup = registration;
            registration = null; // A failed read or write must never leave reusable hints.
            if (lookup != null && lookup.scope == scope && lookup.journal == journal && lookup.session == Session)
            {
                if (lookup.index != index) throw new IOException("Unity mesh index changed during registration.");
                // EditorPrefs has no change notification. A row can move to an
                // apparently empty slot without changing the GUID list.
                bool unchanged = true;
                foreach (var entry in lookup.rows)
                    if (EditorPrefs.GetString(MeshKey(entry.Key), "") != entry.Value)
                    {
                        unchanged = false;
                        break;
                    }
                if (unchanged) return lookup;
            }
            lookup = new Registration { scope = scope, journal = journal, session = Session, index = index };
            ReadInventory(index, lookup);
            return lookup;
        }

        void RegisterMesh(NativeMesh row, string guid)
        {
            registration = RegisterMeshEntry(row, guid);
        }

        Registration RegisterMeshEntry(NativeMesh row, string guid, Action<string> observe = null)
        {
            RecoverReplacement();
            var lookup = RegistrationFor(EditorPrefs.GetString(IndexKey, ""));
            row.guid = guid;
            if (!Guid.TryParseExact(guid, "N", out _) || !ValidMesh(row, guid) || row.superseded)
                throw new IOException("Invalid generated mesh.");
            row.data = RecoveryBundle.Digest(row.Path);
            row.nameLine = SerializedName(row.Path);
            row.meta = RecoveryBundle.Digest(row.Path + ".meta");
            string key = MeshKey(guid);
            if (EditorPrefs.HasKey(key)) throw new IOException("Duplicate generated mesh.");
            // A new generated slot after a local removal never authorizes deleting its predecessor.
            string previousKey = null, original = null, superseded = null;
            if (lookup.slots.Contains((row.owner, row.level)))
            {
                // Never authorize a predecessor write from a cached row.
                var previous = NativeInventory().Find(x => !x.superseded && x.owner == row.owner && x.level == row.level);
                if (previous == null) throw new IOException("Unity mesh slot changed during registration.");
                previousKey = MeshKey(previous.guid);
                original = EditorPrefs.GetString(previousKey, "");
                if (original != lookup.rows[previous.guid]) throw new IOException("Unity mesh changed during registration.");
                previous.superseded = true;
                superseded = JsonUtility.ToJson(previous);
                lookup.rows[previous.guid] = superseded;
                lookup.slots.Remove((row.owner, row.level));
            }
            string json = JsonUtility.ToJson(row);
            lookup.Add(row, json);
            string next = lookup.index.Length == 0 ? guid : lookup.index + "," + guid;
            string intent = null;
            if (previousKey != null)
            {
                intent = new Replacement { scope = journal, index = Hash128.Compute(lookup.index).ToString(),
                    original = original, incoming = json }.Encode();
                if (intent.Length > MaxReplacementLength) throw new IOException("Unity mesh replacement intent too large.");
                WriteCatalogValue(ReplacementKey, intent);
            }
            bool attemptedRow = false, attemptedIndex = false;
            try
            {
                if (previousKey != null)
                {
                    WriteCatalogValue(previousKey, superseded);
                    observe?.Invoke(previousKey);
                }
                if (EditorPrefs.HasKey(key)) throw new IOException("Duplicate generated mesh.");
                attemptedRow = true;
                WriteCatalogValue(key, json);
                observe?.Invoke(key);
                if (EditorPrefs.GetString(IndexKey, "") != lookup.index ||
                    previousKey != null && EditorPrefs.GetString(previousKey) != superseded ||
                    EditorPrefs.GetString(key) != json)
                    throw new IOException("Unity mesh catalog changed during registration.");
                attemptedIndex = true;
                WriteCatalogValue(IndexKey, next);
                observe?.Invoke(IndexKey);
                if (intent != null) ClearReplacement(intent);
            }
            catch (Exception error)
            {
                try
                {
                    // A write may fail after persisting its value. Restore only
                    // the exact bytes we attempted and keep any foreign edits.
                    if (attemptedIndex && EditorPrefs.GetString(IndexKey, "") == next)
                        WriteCatalogValue(IndexKey, lookup.index);
                    if (EditorPrefs.GetString(IndexKey, "") != lookup.index)
                        throw new IOException("Unity mesh index changed during rollback.");
                    if (attemptedRow && EditorPrefs.GetString(key) == json)
                        EditorPrefs.DeleteKey(key);
                    if (previousKey != null && EditorPrefs.GetString(previousKey) == superseded)
                        WriteCatalogValue(previousKey, original);
                    if (previousKey != null && EditorPrefs.GetString(previousKey) != original ||
                        attemptedRow && EditorPrefs.HasKey(key))
                        throw new IOException("Unity mesh rows changed during rollback.");
                    if (intent != null && EditorPrefs.HasKey(ReplacementKey)) ClearReplacement(intent);
                }
                catch (Exception rollback)
                {
                    throw new IOException("Review the incomplete Unity mesh registration.",
                        new AggregateException(error, rollback));
                }
                throw;
            }
            lookup.index = next;
            return lookup;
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

        // Cleanup needs the full set of external references, including scenes.
        static HashSet<string> ExternalDependencies(string scenePath)
        {
            var used = new HashSet<string>(StringComparer.Ordinal);
            foreach (string path in AssetDatabase.GetAllAssetPaths())
            {
                if (path == scenePath || AssetDatabase.IsValidFolder(path)) continue;
                foreach (string dependency in AssetDatabase.GetDependencies(path, false))
                    if (dependency != path) used.Add(dependency);
            }
            return used;
        }

        // A union loses the source of each reference. Batch everything outside
        // the write set, then inspect each target separately so its own path
        // can be ignored without hiding a reference to another target.
        static HashSet<string> AtlasDependencies(string scenePath, HashSet<string> targets)
        {
            var used = new HashSet<string>(StringComparer.Ordinal);
            if (targets.Count == 0) return used;
            var paths = AssetDatabase.GetAllAssetPaths();
            RequireBulk(paths != null, "Missing project asset paths");
            var candidates = new List<string>(paths.Length);
            foreach (string path in paths)
            {
                RequireBulk(!string.IsNullOrEmpty(path), "Missing project asset path");
                if (path != scenePath && !targets.Contains(path) && !AssetDatabase.IsValidFolder(path))
                    candidates.Add(path);
            }
            void Collect(string[] dependencies, string self)
            {
                RequireBulk(dependencies != null, "Missing atlas dependencies");
                foreach (string dependency in dependencies)
                {
                    RequireBulk(!string.IsNullOrEmpty(dependency), "Missing atlas dependency");
                    if (dependency != self && targets.Contains(dependency)) used.Add(dependency);
                }
            }
            if (candidates.Count != 0) Collect(AssetDatabase.GetDependencies(candidates.ToArray(), false), null);
            foreach (string target in targets)
                Collect(AssetDatabase.GetDependencies(target, false), target);
            return used;
        }

        // A paired write must still target the original slot, not a replacement
        // assigned to the renderer, a duplicated link or a saved scene copy.
        bool CanUpdate(NativeMesh row, GameObject go, Mesh mesh, bool reconnect = false,
                       Lazy<HashSet<string>> dependencies = null)
        {
            if (!LocalMeshOwnersMatch(row, go, mesh, reconnect, true)) return false;
            string assetPath = AssetDatabase.GetAssetPath(mesh);
            if (dependencies != null) return !dependencies.Value.Contains(assetPath);
            // Query the union of direct dependencies once per write. Exclude the
            // owning scene and the asset itself before collecting the union.
            string scenePath = go.scene.path;
            string[] paths = AssetDatabase.GetAllAssetPaths();
            if (paths == null) return false;
            var candidates = new List<string>(paths.Length);
            foreach (string path in paths)
            {
                if (string.IsNullOrEmpty(path)) return false;
                if (path != assetPath && path != scenePath && !AssetDatabase.IsValidFolder(path))
                    candidates.Add(path);
            }
            if (candidates.Count == 0) return true;
            var used = AssetDatabase.GetDependencies(candidates.ToArray(), false);
            return used != null && Array.IndexOf(used, assetPath) < 0;
        }

        // A converted inventory only changes renderer visibility. Its mesh references
        // stay valid for the duration of the inventory, even when many decals convert.
        sealed class MeshOwnerLookup
        {
            public readonly ILookup<string, BlendityLink> Links = Resources.FindObjectsOfTypeAll<BlendityLink>()
                .SelectMany(link => Enumerable.Range(0, MaxLevels)
                    .Select(level => new { link, guid = link.MeshAssetGuid(level) }))
                .Where(slot => !string.IsNullOrEmpty(slot.guid))
                .ToLookup(slot => slot.guid, slot => slot.link);
            public readonly ILookup<Mesh, MeshFilter> Filters = Resources.FindObjectsOfTypeAll<MeshFilter>()
                .Where(filter => filter.sharedMesh).ToLookup(filter => filter.sharedMesh);
            public readonly ILookup<Mesh, SkinnedMeshRenderer> Skins = Resources.FindObjectsOfTypeAll<SkinnedMeshRenderer>()
                .Where(skin => skin.sharedMesh).ToLookup(skin => skin.sharedMesh);
            public readonly ILookup<Mesh, MeshCollider> Colliders = Resources.FindObjectsOfTypeAll<MeshCollider>()
                .Where(collider => collider.sharedMesh).ToLookup(collider => collider.sharedMesh);
        }

        bool LocalMeshOwnersMatch(NativeMesh row, GameObject go, Mesh mesh, bool reconnect, bool allowRename,
                                  MeshOwnerLookup lookup = null)
        {
            if (row == null || row.superseded || !mesh) return false;
            string assetPath = AssetDatabase.GetAssetPath(mesh);
            if (!VerifiedAsset(row, assetPath, allowRename) || !string.IsNullOrEmpty(row.package) && !row.pinned ||
                AssetDatabase.LoadMainAssetAtPath(assetPath) != mesh ||
                row.level == 0 && OwnMesh(go) != mesh && (!reconnect || OwnMesh(go)) || !string.IsNullOrEmpty(row.retired)) return false;
            foreach (var link in lookup?.Links[row.guid] ?? Resources.FindObjectsOfTypeAll<BlendityLink>())
                for (int i = 0; i < MaxLevels; ++i)
                    if (link.MeshAssetGuid(i) == row.guid && (link.gameObject != go || row.level != i)) return false;
            GameObject target = go;
            if (row.level > 0)
            {
                var part = Part(go, BlendityPart.Level, row.level);
                if (!part || !part.TryGetComponent<MeshFilter>(out var lod) || lod.sharedMesh != mesh && (!reconnect || lod.sharedMesh)) return false;
                target = part.gameObject;
            }
            foreach (var filter in lookup?.Filters[mesh] ?? Resources.FindObjectsOfTypeAll<MeshFilter>())
                if (filter.sharedMesh == mesh && filter.gameObject != target && !Follows(filter.gameObject, row)) return false;
            foreach (var skin in lookup?.Skins[mesh] ?? Resources.FindObjectsOfTypeAll<SkinnedMeshRenderer>())
                if (skin.sharedMesh == mesh && (row.level != 0 || skin.gameObject != go)) return false;
            foreach (var collider in lookup?.Colliders[mesh] ?? Resources.FindObjectsOfTypeAll<MeshCollider>())
                if (collider.sharedMesh == mesh && (row.level != 0 ||
                    !collider.TryGetComponent<BlendityPart>(out var marker) || marker.Role != BlendityPart.ColliderRole ||
                    marker.GeneratedCollider != collider || !collider.transform.parent ||
                    (collider.transform.parent != ColliderGroup(go.transform) &&
                     !FollowerCollider(collider.transform.parent, row)))) return false;
            return true;
        }

        void PersistChange(NativeMesh row, Mesh mesh)
        {
            if (row == null) { MeshChanged(mesh); return; }
            EditorUtility.SetDirty(mesh);
            AssetDatabase.SaveAssetIfDirty(mesh);
            row.data = RecoveryBundle.Digest(AssetDatabase.GetAssetPath(mesh));
            row.nameLine = SerializedName(AssetDatabase.GetAssetPath(mesh));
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

        // Retirement stays restricted to the original generated path even if an
        // artist has moved the asset. Updates follow its verified GUID instead.
        bool Imported(NativeMesh row) => VerifiedAsset(row, row.Path, false);

        bool VerifiedAsset(NativeMesh row, string path, bool allowRename = true)
        {
            return path.StartsWith("Assets/", StringComparison.Ordinal) && path.EndsWith(".asset", StringComparison.OrdinalIgnoreCase) &&
                AssetDatabase.GUIDToAssetPath(row.guid) == path && AssetDatabase.AssetPathToGUID(path) == row.guid &&
                AssetDatabase.LoadMainAssetAtPath(path) is Mesh mesh && !meshStale.ContainsKey(mesh) &&
                !EditorUtility.IsDirty(mesh) && (RecoveryBundle.Same(path, row.data, row.meta) ||
                    allowRename && OnlyNameChanged(row, path, mesh));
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
