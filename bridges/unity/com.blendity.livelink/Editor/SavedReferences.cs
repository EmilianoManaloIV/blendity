// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using Row = Blendity.LiveLink.NativeReferences.Row;

namespace Blendity.LiveLink
{
    public sealed partial class LiveLinkApplier
    {
        bool saveOnly, refreshAfterPage;
        SavedReferences saved;
        SavedReferences.Delta savedPage;

        void SavedControl(LiveLinkMessage message)
        {
            var j = message.Json;
            if (scope == null || j.ContainsKey("bin") || message.Bin?.Length > 0) return;
            CheckLocal();
            if (message.Type == "save1549")
            {
                if (!(j.Get("autosaves") is bool automatic)) return;
                saveOnly = true;
                saved = SavedReferences.Prepare(SceneManager.GetActiveScene());
                saved?.Bind(scope.Pair, j.GetString("epoch"), automatic);
                if (saved != null && !saved.HasSnapshot)
                    receiver.Report = "Save this Unity scene to share its native meshes.";
                return;
            }
            if (savedPage == null || !referenceTransfer.ConfirmLastPage(j.GetString("request"))) return;
            saved.Acknowledge(savedPage);
            savedPage = null;
            if (refreshAfterPage && saved.Pending().HasChanges) SavedChanged(saved);
        }

        internal void SavedChanged(SavedReferences source)
        {
            if (saved == source && scope != null && scope.Ready && localKey == SceneKey())
                LiveLinkClient.SendReference(this, SavedReferences.Notification);
        }
    }

    // Unity's sceneSaved event identifies a successful write but doesn't report its
    // origin. Automatic save providers can opt in by using this entry point.
    public static class LiveLinkSceneSave
    {
        internal static bool Automatic { get; private set; }

        public static bool SaveAutomatically(Scene scene)
        {
            if (Automatic || !scene.isLoaded || string.IsNullOrEmpty(scene.path)) return false;
            Automatic = true;
            try { return EditorSceneManager.SaveScene(scene); }
            finally { Automatic = false; }
        }
    }

    // A snapshot belongs to the open scene, not the socket. A reconnect while
    // editing must never fall through to reading the currently visible transforms.
    internal sealed class SavedReferences
    {
        internal const string Notification = "{\"t\":\"saved1549\"}";
        static SavedReferences current;
        readonly Scene scene;
        readonly string path;
        readonly string sceneKey, sessionKey;
        readonly ReferenceDeletions deletions = new ReferenceDeletions();
        string savingPath, binding;
        bool autosaves, active, received, triedDirty, triedClean, blocked;
        Proof seeded;
        Snapshot latest, acknowledged;
        public bool HasSnapshot => latest != null;

        SavedReferences(Scene main)
        {
            scene = main;
            path = main.path;
            sceneKey = LiveLinkApplier.SceneKey();
            sessionKey = SessionKey(path);
            deletions.Bind(scene, path, "");
        }

        static string SessionKey(string scenePath) =>
            "Blendity.SavedRows." + Hash128.Compute(Application.dataPath + "/" + scenePath);

        static bool Main(Scene main)
        {
            return main.IsValid() && main.isLoaded && main == SceneManager.GetActiveScene() &&
                !EditorApplication.isPlayingOrWillChangePlaymode && !EditorSceneManager.IsPreviewScene(main) &&
                PrefabStageUtility.GetCurrentPrefabStage() == null && !string.IsNullOrEmpty(main.path);
        }

        public bool Matches(Scene main) => main == scene && main.path == path &&
            LiveLinkApplier.SceneKey() == sceneKey;

        public static SavedReferences Prepare(Scene main)
        {
            if (!Main(main)) return null;
            if (current == null || !current.Matches(main))
            {
                if (current != null) Close(current.scene);
                current = new SavedReferences(main);
            }
            current.Seed();
            return current;
        }

        // Retry a dirty first open only while the bridge has yet to apply scene data.
        internal static void BeforeIncoming()
        {
            if (current == null || current.received) return;
            if (Main(current.scene) && current.Matches(current.scene)) current.Seed();
            current.received = true;
        }

        public static void Close(Scene main)
        {
            if (current == null) return;
            if (current.scene != main)
            {
                current.deletions.ForgetMovedOwners(main);
                return;
            }
            current.deletions.Clear();
            current = null;
        }

        public void Bind(string pair, string epoch, bool automatic)
        {
            if (seeded != null && (seeded.pair != pair || seeded.pair != Pair() ||
                (seeded.automatic && !automatic)))
            {
                latest = null;
                seeded = null;
                deletions.Clear();
                deletions.Bind(scene, path, "");
                BlockSeed();
            }
            string key = pair + "/" + epoch;
            if (binding != key || string.IsNullOrEmpty(epoch)) acknowledged = null;
            binding = key;
            autosaves = automatic;
            active = true;
        }

        public static void Saving(Scene main, string destination)
        {
            if (current != null && current.scene == main) current.savingPath = destination;
        }

        public static void Saved(Scene main)
        {
            // Another room may have replaced the open cache. Mark the written
            // scene itself before checking that cache. An eligible capture below
            // replaces this marker with a proof only after it succeeds.
            if (LiveLinkSceneSave.Automatic && !string.IsNullOrEmpty(main.path))
                SessionState.SetString(SessionKey(main.path), "blocked");
            var cache = current;
            if (cache == null || cache.scene != main) return;
            string destination = cache.savingPath;
            cache.savingPath = null;
            if (destination != cache.path || main.path != cache.path) return;
            // An ignored save replaces the file on disk even when another scene
            // is active. Invalidate before checking the active scene's identity.
            cache.BlockSeed();
            if (!Main(main) || !cache.Matches(main) || (LiveLinkSceneSave.Automatic && !cache.autosaves)) return;
            LiveLinkClient.Applier?.InvalidateSavedOwners();
            cache.seeded = null;
            bool changed = cache.Capture(true);
            cache.Remember();
            if (changed && cache.active) LiveLinkClient.Applier?.SavedChanged(cache);
        }

        [Serializable]
        sealed class Proof
        {
            public string guid, pair, file, rows;
            public bool automatic;
        }

        string Pair()
        {
            if (string.IsNullOrEmpty(sceneKey)) return "";
            string pair = EditorPrefs.GetString(sceneKey, "");
            if (string.IsNullOrEmpty(pair)) return "";
            return EditorPrefs.GetString("Blendity.PairOwner." + Hash128.Compute(pair), sceneKey) == sceneKey
                ? pair : "";
        }

        void BlockSeed()
        {
            blocked = true;
            if (Pair() != "" || SessionState.GetString(sessionKey, "") != "")
                SessionState.SetString(sessionKey, "blocked");
        }

        // Keep only fixed-size digests. Frame every field, including null arrays,
        // and stream the exact numeric bytes without copying whole mesh buffers.
        static string Fingerprint(Snapshot snapshot)
        {
            if (snapshot.Skipped != 0) return null;
            using (var hash = SHA256.Create())
            using (var stream = new CryptoStream(Stream.Null, hash, CryptoStreamMode.Write))
            using (var writer = new BinaryWriter(stream, Encoding.UTF8, true))
            {
                var buffer = new byte[65536];
                void Text(string value)
                {
                    writer.Write(value != null);
                    if (value != null) writer.Write(value);
                }
                void Numbers(Array values)
                {
                    writer.Write(values?.Length ?? -1);
                    if (values == null) return;
                    int size = Buffer.ByteLength(values);
                    for (int offset = 0; offset < size;)
                    {
                        int length = Math.Min(buffer.Length, size - offset);
                        Buffer.BlockCopy(values, offset, buffer, 0, length);
                        writer.Write(buffer, 0, length);
                        offset += length;
                    }
                }
                writer.Write(snapshot.Groups.Count);
                foreach (var group in snapshot.Groups.OrderBy(item => item.Key, StringComparer.Ordinal))
                {
                    if (!ReferenceTransfer.CanPackGroup(group.Value)) return null;
                    Text(group.Key);
                    writer.Write(group.Value.Count);
                    foreach (var row in group.Value)
                    {
                        Text(row.@object);
                        Text(row.component);
                        Text(row.asset);
                        Text(row.prefab);
                        Text(row.name);
                        Text(row.group);
                        Numbers(row.groupWorld);
                        writer.Write(row.groupCount);
                        writer.Write(row.retired?.Length ?? -1);
                        if (row.retired != null)
                            foreach (var alias in row.retired)
                            {
                                Text(alias.@object);
                                Text(alias.component);
                            }
                        writer.Write(row.layers?.Length ?? -1);
                        if (row.layers != null)
                            foreach (string layer in row.layers) Text(layer);
                        writer.Write(row.visible);
                        Numbers(row.world);
                        Numbers(row.positions);
                        Numbers(row.triangles);
                    }
                }
                writer.Flush();
                stream.FlushFinalBlock();
                return Convert.ToBase64String(hash.Hash);
            }
        }

        void Remember()
        {
            string pair = Pair();
            if (pair == "" || scene.isDirty || latest.Skipped != 0) return;
            try
            {
                string rows = Fingerprint(latest);
                if (rows == null) return;
                var proof = new Proof { guid = AssetDatabase.AssetPathToGUID(path), pair = pair,
                    automatic = LiveLinkSceneSave.Automatic,
                    file = RecoveryBundle.Digest(path), rows = rows };
                SessionState.SetString(sessionKey, JsonUtility.ToJson(proof));
            }
            catch (IOException) { /* Leave the scene blocked until its next successful save. */ }
            catch (UnauthorizedAccessException) { }
            catch (OverflowException) { }
        }

        void Seed()
        {
            if (latest != null || blocked || received) return;
            bool dirty = scene.isDirty;
            if (dirty ? triedDirty : triedClean) return;
            if (dirty) triedDirty = true;
            else triedClean = true;
            string stored = SessionState.GetString(sessionKey, "");
            if (stored == "")
            {
                if (!dirty) Capture(false);
                return;
            }
            if (stored == "blocked") return;
            try
            {
                var proof = JsonUtility.FromJson<Proof>(stored);
                if (proof == null || string.IsNullOrEmpty(proof.guid) || string.IsNullOrEmpty(proof.pair) ||
                    string.IsNullOrEmpty(proof.rows) || proof.guid != AssetDatabase.AssetPathToGUID(path) ||
                    proof.pair != Pair() || proof.file != RecoveryBundle.Digest(path)) return;
                var next = new Snapshot();
                var owners = new List<(GameObject owner, Row row)>();
                bool complete = NativeReferences.Capture(scene, next.Add,
                    (owner, row) => owners.Add((owner, row)), () => ++next.Skipped);
                if ((!complete && !dirty) || !Main(scene) || !Matches(scene) ||
                    proof.rows != Fingerprint(next)) return;
                foreach (var item in owners) deletions.Observe(item.owner, item.row);
                latest = next;
                seeded = proof;
            }
            catch (IOException) { /* Missing or unreadable files cannot prove a saved version. */ }
            catch (UnauthorizedAccessException) { }
            catch (OverflowException) { }
            catch (ArgumentException) { }
        }

        // Compare complete placements, including all prefab children. Capture
        // allocates detached arrays, so neither edits nor later saves mutate them.
        static string Key(Row row) => string.IsNullOrEmpty(row.group)
            ? row.@object + "/" + row.component : row.group + "/instance1544";

        static bool Equal(Row a, Row b) => ReferenceTransfer.Header(a) == ReferenceTransfer.Header(b) &&
            a.positions.SequenceEqual(b.positions) && a.triangles.SequenceEqual(b.triangles);

        static bool Equal(List<Row> a, List<Row> b)
        {
            if (ReferenceEquals(a, b)) return true;
            if (a.Count != b.Count) return false;
            for (int i = 0; i < a.Count; ++i)
                if (!Equal(a[i], b[i])) return false;
            return true;
        }

        internal sealed class Snapshot
        {
            public readonly Dictionary<string, List<Row>> Groups = new Dictionary<string, List<Row>>();
            public readonly HashSet<string> Deleted = new HashSet<string>();
            public int Skipped;

            public void Add(Row row)
            {
                string key = Key(row);
                if (!Groups.TryGetValue(key, out var parts)) Groups.Add(key, parts = new List<Row>());
                parts.Add(row);
            }
        }

        bool Capture(bool afterSave)
        {
            var next = new Snapshot();
            NativeReferences.Capture(scene, next.Add, deletions.Observe, () => ++next.Skipped);
            var removed = afterSave ? deletions.ConfirmedOnSave() : deletions.Confirmed();
            foreach (string target in removed) next.Deleted.Add(target);

            bool changed = latest == null || !next.Deleted.IsSubsetOf(latest.Deleted);
            if (latest != null)
            {
                foreach (var key in next.Groups.Keys.ToArray())
                {
                    var parts = next.Groups[key];
                    if (latest.Groups.TryGetValue(key, out var old) && Equal(old, parts))
                        next.Groups[key] = old;
                    else changed = true;
                }
            }
            latest = next;
            return changed;
        }

        // Keep the complete saved version pinned until the final page receipt.
        // Omitted/unsupported rows do not create tombstones.
        internal sealed class Delta
        {
            public readonly Snapshot Version;
            public bool HasChanges => changed.Count != 0 || Removed.Count != 0;
            public readonly List<string> Removed = new List<string>();
            readonly List<List<Row>> changed = new List<List<Row>>();

            internal Delta(Snapshot version, Snapshot previous)
            {
                Version = version;
                if (version == null) return;
                foreach (var entry in version.Groups)
                {
                    if (previous != null && previous.Groups.TryGetValue(entry.Key, out var parts) &&
                        Equal(parts, entry.Value)) continue;
                    changed.Add(entry.Value);
                }
                foreach (string target in version.Deleted)
                    if (previous == null || !previous.Deleted.Contains(target)) Removed.Add(target);
            }

            public void Emit(Action<Row> emit, Action skip)
            {
                if (Version == null) return;
                for (int i = 0; i < Version.Skipped; ++i) skip();
                foreach (var parts in changed)
                    foreach (var row in parts) emit(row);
            }
        }

        public bool IsLatest(Delta sent) => sent.Version == latest;
        public Delta Pending() => new Delta(latest, acknowledged);
        public void Acknowledge(Delta sent) => acknowledged = sent.Version;
    }
}
