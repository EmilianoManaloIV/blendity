// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.Collections.Generic;
using System.Globalization;
using System.Text;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;

namespace Blendity.LiveLink
{
    public sealed partial class LiveLinkApplier
    {
        readonly ReferenceTransfer referenceTransfer = new ReferenceTransfer();

        readonly ReferenceDeletions referenceDeletions = new ReferenceDeletions();

        internal void DropReferences()
        {
            referenceTransfer.Clear();
            savedPage = null;
            referenceDeletions.Clear();
        }

        void PollReferences(LiveLinkMessage message)
        {
            var j = message.Json;
            if (scope == null || !scope.Ready || !receiver.Matches(j) || (message.Bin != null && message.Bin.Length != 0) ||
                j.ContainsKey("bin") || j.ContainsKey("revision126") ||
                scope.Pair != j.GetString("project") + "/" + j.GetString("branch") + "/" + j.GetString("scene"))
                return;
            CheckLocal();
            var scene = SceneManager.GetActiveScene();
            if (!scene.isLoaded || string.IsNullOrEmpty(scene.path) || EditorApplication.isPlayingOrWillChangePlaymode ||
                EditorApplication.isCompiling || EditorApplication.isUpdating || PrefabStageUtility.GetCurrentPrefabStage() != null)
            {
                DropReferences();
                return;
            }
            if (saveOnly)
            {
                if (saved == null || !saved.Matches(scene)) return;
                referenceTransfer.Poll(j, emit =>
                {
                    if (referenceTransfer.FirstPage || savedPage == null) savedPage = saved.Pending();
                    refreshAfterPage = !saved.IsLatest(savedPage);
                    savedPage.Emit(emit, referenceTransfer.Skip);
                }, line => LiveLinkClient.SendReference(this, line), () => savedPage.Removed, true);
                return;
            }
            if (LiveLinkClient.Applier == this)
                referenceDeletions.Bind(scene, scope.Pair, j.GetString("session"));
            referenceTransfer.Poll(j, emit => NativeReferences.Capture(scene, emit, referenceDeletions.Observe, referenceTransfer.Skip),
                line => LiveLinkClient.SendReference(this, line), referenceDeletions.Confirmed);
        }
    }

    sealed class ReferenceDeletions
    {
        [Serializable]
        sealed class Target
        {
            public string @object, component, asset;
            [NonSerialized] public GameObject owner;
            [NonSerialized] public HashSet<int> hierarchy;
            [NonSerialized] public bool destroyed;
        }

        readonly Dictionary<string, Target> tracked = new Dictionary<string, Target>();
        Scene scene;
        string pair, session;

        public void Bind(Scene current, string scope, string connection)
        {
            if (scene == current && pair == scope && session == connection) return;
            Clear();
            scene = current;
            pair = scope;
            session = connection;
            ObjectChangeEvents.changesPublished += Changed;
        }

        public void Clear()
        {
            ObjectChangeEvents.changesPublished -= Changed;
            tracked.Clear();
            scene = default;
            pair = session = null;
        }

        public void Observe(GameObject go, NativeReferences.Row row)
        {
            var key = row.@object + "/" + row.component;
            if (go.scene != scene || (tracked.Count >= 32768 && !tracked.ContainsKey(key))) return;
            var ancestors = new HashSet<int>();
            for (Transform p = go.transform; p; p = p.parent) ancestors.Add(p.gameObject.GetInstanceID());
            tracked[key] = new Target { @object = row.@object, component = row.component,
                asset = row.asset, owner = go, hierarchy = ancestors };
        }

        void Changed(ref ObjectChangeEventStream stream)
        {
            if (!scene.isLoaded || scene != SceneManager.GetActiveScene() || EditorApplication.isPlayingOrWillChangePlaymode)
                return;
            var roots = new HashSet<int>();
            for (int i = 0; i < stream.length; ++i)
            {
                if (stream.GetEventType(i) != ObjectChangeKind.DestroyGameObjectHierarchy) continue;
                stream.GetDestroyGameObjectHierarchyEvent(i, out var change);
                if (change.scene == scene) roots.Add(change.instanceId);
            }
            if (roots.Count == 0) return;
            foreach (var item in tracked.Values)
                if (!item.owner && item.hierarchy.Overlaps(roots)) item.destroyed = true;
        }

        public void ForgetMovedOwners(Scene closing)
        {
            // A moved owner can unload before its original scene is saved again.
            // Check each owner's current scene while children are still alive.
            foreach (var item in tracked.Values)
                if (item.owner && item.owner.scene == closing) item.owner = null;
        }

        public IEnumerable<string> Confirmed() => ConfirmedTargets(null);

        public IEnumerable<string> ConfirmedOnSave()
        {
            if (!scene.IsValid() || !scene.isLoaded || scene != SceneManager.GetActiveScene()) yield break;
            string guid = AssetDatabase.AssetPathToGUID(scene.path);
            if (string.IsNullOrEmpty(guid)) yield break;
            foreach (string target in ConfirmedTargets(guid)) yield return target;
        }

        IEnumerable<string> ConfirmedTargets(string savedGuid)
        {
            foreach (var item in tracked.Values)
            {
                // A save can precede the destroy notification. Require the original
                // managed wrapper to survive while its native GameObject is gone.
                if (savedGuid == null && !item.destroyed) continue;
                if (ReferenceEquals(item.owner, null)) continue;
                if (item.owner)
                {
                    item.destroyed = false;
                    // Unloading a different scene later must not retire a moved owner.
                    if (savedGuid != null && item.owner.scene != scene) item.owner = null;
                    continue;
                }
                if (!GlobalObjectId.TryParse(item.@object, out var id)) continue;
                if (savedGuid != null && (id.identifierType != 2 || id.targetObjectId == 0 ||
                    id.assetGUID.ToString() != savedGuid)) continue;
                // Undo can restore a hidden or unsupported renderer before the next poll.
                var restored = GlobalObjectId.GlobalObjectIdentifierToObjectSlow(id);
                if (restored)
                {
                    item.destroyed = false;
                    if (savedGuid != null) item.owner = restored as GameObject;
                    continue;
                }
                yield return JsonUtility.ToJson(item);
            }
        }
    }

    // One immutable page per request. The socket owner checks the binding
    // again on every line. Never infer deletion from an incomplete observation.
    public sealed class ReferenceTransfer
    {
        const int Limit = 8 << 20;
        const int Chunk = 2048;
        byte[] payload;
        int next;
        ulong latest;

        public void Clear()
        {
            payload = null;
            next = 0;
            latest = 0;
            CompletedRequest = null;
            startRow = nextRow = skipped = 0;
        }

        // BRF1 keeps each local mesh contiguous. Polls grant 16 independently
        // padded 2 KiB chunks, exactly as before. Pages are partial observations:
        // only an explicit tombstone can remove a reference.
        const int Page = 32 << 20;
        const int MaxPage = 256 << 20;
        int startRow, nextRow;
        int skipped;
        public void Skip() { ++skipped; }

        static void Word(System.IO.MemoryStream stream, int value)
        {
            for (int i = 0; i != 4; ++i) stream.WriteByte((byte)(value >> (8 * i)));
        }

        static void ArrayBytes(System.IO.MemoryStream stream, Array data)
        {
            int at = checked((int)stream.Position), length = Buffer.ByteLength(data);
            stream.SetLength(checked(at + length));
            var buffer = stream.GetBuffer();
            Buffer.BlockCopy(data, 0, buffer, at, length);
            if (!BitConverter.IsLittleEndian)
                for (int i = at; i < at + length; i += 4) Array.Reverse(buffer, i, 4);
            stream.Position = at + length;
        }

        string CompletedRequest { get; set; }
        internal bool FirstPage => startRow == 0;

        // With receipts, a dropped or rejected page must be retried at the same
        // boundary. Only a matching receipt can advance the cursor.
        internal bool ConfirmLastPage(string request)
        {
            if (CompletedRequest == null || request != CompletedRequest) return false;
            CompletedRequest = null;
            startRow = nextRow;
            return FirstPage;
        }

        internal static string Header(NativeReferences.Row row)
        {
            var header = new NativeReferences.Row {
                @object = row.@object, component = row.component, asset = row.asset,
                name = row.name, group = row.group, groupWorld = row.groupWorld, groupCount = row.groupCount, retired = row.retired,
                prefab = row.prefab, layers = row.layers, visible = row.visible, world = row.world
            };
            return JsonUtility.ToJson(header);
        }

        static long PackedRowSize(NativeReferences.Row row, int headerBytes)
        {
            if (headerBytes > 65536) return MaxPage;
            return headerBytes + 12L + (row.positions.LongLength + row.triangles.LongLength) * 4L;
        }

        static bool FitsGroup(int count, long size) => count <= 32768 && size <= MaxPage - 20;

        // A placement can start its own page even when it exceeds the soft
        // boundary. Only a group the packer would skip invalidates a proof.
        internal static bool CanPackGroup(List<NativeReferences.Row> parts)
        {
            long size = 0;
            foreach (var row in parts)
            {
                if (parts.Count != (row.groupCount == 0 ? 1 : row.groupCount)) return false;
                size += PackedRowSize(row, Encoding.UTF8.GetByteCount(Header(row)));
                if (!FitsGroup(parts.Count, size)) return false;
            }
            return parts.Count > 0;
        }

        byte[] Packed(Action<Action<NativeReferences.Row>> capture, Func<IEnumerable<string>> deleted)
        {
            int rowIndex = 0, rows = 0, removed = 0;
            skipped = nextRow = 0;
            using (var stream = new System.IO.MemoryStream())
            {
                stream.Position = 20;
                // A page boundary must never split one placed instance. Count
                // instances, not renderers, when resuming a multi-page transfer.
                var pending = new List<(NativeReferences.Row row, byte[] data)>();
                long size = 0;
                capture(row =>
                {
                    if (nextRow != 0) return;
                    var data = Encoding.UTF8.GetBytes(Header(row));
                    pending.Add((row, data));
                    size += PackedRowSize(row, data.Length);
                    if (pending.Count < row.groupCount) return;
                    if (rowIndex++ >= startRow)
                    {
                        if (!FitsGroup(pending.Count, size)) ++skipped;
                        else if (rows != 0 && (rows + pending.Count > 32768 || stream.Position + size > Page))
                            nextRow = rowIndex - 1;
                        else foreach (var part in pending)
                        {
                            Word(stream, part.data.Length);
                            Word(stream, part.row.positions.Length);
                            Word(stream, part.row.triangles.Length);
                            stream.Write(part.data, 0, part.data.Length);
                            ArrayBytes(stream, part.row.positions);
                            ArrayBytes(stream, part.row.triangles);
                            ++rows;
                        }
                    }
                    pending.Clear();
                    size = 0;
                });
                if (deleted != null)
                    foreach (var target in deleted())
                    {
                        var data = Encoding.UTF8.GetBytes(target);
                        if (data.Length > 65536 || stream.Position + data.Length + 4 > MaxPage || removed >= 32768)
                        {
                            ++skipped;
                            continue;
                        }
                        Word(stream, data.Length);
                        stream.Write(data, 0, data.Length);
                        ++removed;
                    }
                stream.Position = 0;
                Word(stream, 0x31465242);  // BRF1
                Word(stream, rows);
                Word(stream, removed);
                Word(stream, skipped);
                Word(stream, nextRow == 0 ? 0 : 1);
                return stream.ToArray();
            }
        }

        static byte[] Snapshot(Action<Action<NativeReferences.Row>> capture, Func<IEnumerable<string>> deleted)
        {
            const string end = "],\"deleted\":[]}";
            var json = new StringBuilder("{\"complete\":false,\"rows\":[");
            int remaining = Limit - json.Length - end.Length;
            bool comma = false;
            capture(row =>
            {
                if (row.positions.Length + (long)row.triangles.Length > remaining / 2) return;
                string text = JsonUtility.ToJson(row);
                int size = Encoding.UTF8.GetByteCount(text) + (comma ? 1 : 0);
                if (size > remaining) return;
                if (comma) json.Append(',');
                json.Append(text);
                comma = true;
                remaining -= size;
            });
            json.Append("],\"deleted\":[");
            comma = false;
            if (deleted != null)
                foreach (var target in deleted())
                {
                    int length = Encoding.UTF8.GetByteCount(target) + (comma ? 1 : 0);
                    if (length > remaining) break;
                    if (comma) json.Append(',');
                    json.Append(target);
                    remaining -= length;
                    comma = true;
                }
            return Encoding.UTF8.GetBytes(json.Append("]}").ToString());
        }

        [Serializable]
        sealed class Reply
        {
            public string t = "referenceChunk127";
            public string peer, session, scene, request, data;
            public int offset, total;
        }

        public void Poll(Dictionary<string, object> j, Action<Action<NativeReferences.Row>> capture,
                         Func<string, bool> send, Func<IEnumerable<string>> deleted = null, bool receipts = false)
        {
            string request = j.GetString("request");
            if (!ulong.TryParse(request, NumberStyles.None, CultureInfo.InvariantCulture, out var ticket) ||
                ticket == 0 || request != ticket.ToString(CultureInfo.InvariantCulture)) return;
            double offset = j.GetNumber("offset", -1);
            if (offset == 0 && ticket > latest)
            {
                latest = ticket;
                CompletedRequest = null;
                next = 0;
                payload = null;
                if (j.GetNumber("packed127") == 1)
                    payload = Packed(capture, deleted);
                else
                {
                    startRow = nextRow = 0;
                    payload = Snapshot(capture, deleted);
                }
            }
            if (ticket != latest || payload == null || offset != next) return;
            var reply = new Reply { peer = j.GetString("peer"), session = j.GetString("session"),
                scene = j.GetString("scene"), request = request, total = payload.Length };
            for (int i = 0; i < 16; ++i)
            {
                int count = Math.Min(Chunk, payload.Length - next);
                reply.offset = next;
                reply.data = Convert.ToBase64String(payload, next, count);
                if (!send(JsonUtility.ToJson(reply))) { payload = null; return; }
                next += count;
                if (next == payload.Length)
                {
                    if (receipts) CompletedRequest = request;
                    else startRow = nextRow;
                    payload = null;
                    return;
                }
            }
        }
    }

    public static class NativeReferences
    {
        [Serializable]
        public sealed class Alias
        {
            public string @object, component;
        }

        [Serializable]
        public sealed class Row
        {
            public string @object, component, asset, prefab;
            public string name, group;
            public float[] groupWorld;
            public int groupCount;
            public Alias[] retired;
            public string[] layers;
            public bool visible;
            public float[] world, positions;
            public int[] triangles;
        }

        static string Token(UnityEngine.Object value)
        {
            var id = GlobalObjectId.GetGlobalObjectIdSlow(value);
            if (id.identifierType == 0 || id.targetObjectId == 0 ||
                GlobalObjectId.GlobalObjectIdentifierToObjectSlow(id) != value) return null;
            return id.ToString();
        }

        static bool Generated(Transform node)
        {
            for (; node; node = node.parent)
                if (node.GetComponent<BlendityLink>() || node.GetComponent<BlendityPart>() ||
                    node.name == LiveLinkApplier.RootName) return true;
            return false;
        }

        static bool Finite(float n) => !float.IsNaN(n) && !float.IsInfinity(n);

        static bool ValidTriangles(int[] indices, int count)
        {
            if (indices.Length == 0 || indices.Length % 3 != 0) return false;
            for (int i = 0; i < indices.Length; i += 3)
            {
                int a = indices[i], b = indices[i + 1], c = indices[i + 2];
                if ((uint)a >= count || (uint)b >= count || (uint)c >= count ||
                    a == b || b == c || c == a) return false;
            }
            return true;
        }

        static Row Read(Renderer renderer, Mesh source)
        {
            var go = renderer.gameObject;
            var component = renderer is MeshRenderer ? (Component)go.GetComponent<MeshFilter>() : renderer;
            if (!source || !component || !EditorUtility.IsPersistent(source) ||
                AssetDatabase.GetAssetPath(source).StartsWith("Assets/Blendity Live Link/", StringComparison.OrdinalIgnoreCase))
                return null;
            var meshId = Token(source);
            var row = new Row { @object = Token(go), component = Token(component) };
            if (meshId == null || row.@object == null || row.component == null) return null;
            row.asset = "mesh_" + meshId;
            row.prefab = PrefabUtility.GetPrefabAssetPathOfNearestInstanceRoot(go) ?? "";
            row.layers = new[] { LayerMask.LayerToName(go.layer) };
            row.visible = go.activeInHierarchy && renderer.enabled && !renderer.forceRenderingOff &&
                          !SceneVisibilityManager.instance.IsHidden(go);
            row.world = new float[16];
            var matrix = go.transform.localToWorldMatrix;
            for (int i = 0; i < 16; ++i) row.world[i] = matrix[i];
            if (!Array.TrueForAll(row.world, Finite)) return null;
            for (int i = 0; i < source.subMeshCount; ++i)
                if (source.GetTopology(i) != MeshTopology.Triangles) return null;
            Mesh baked = null;
            try
            {
                if (renderer is SkinnedMeshRenderer skin)
                {
                    baked = new Mesh();
                    skin.BakeMesh(baked, false);
                }
                var mesh = baked ? baked : source;
                var vertices = mesh.vertices;
                row.triangles = mesh.triangles;
                if (vertices.Length < 3 || !ValidTriangles(row.triangles, vertices.Length))
                    return null;
                row.positions = new float[checked(vertices.Length * 3)];
                for (int i = 0; i < vertices.Length; ++i)
                {
                    var placed = matrix.MultiplyPoint3x4(vertices[i]);
                    if (!Finite(placed.x) || !Finite(placed.y) || !Finite(placed.z)) return null;
                    row.positions[i * 3] = vertices[i].x;
                    row.positions[i * 3 + 1] = vertices[i].y;
                    row.positions[i * 3 + 2] = vertices[i].z;
                }
                return Array.TrueForAll(row.positions, Finite) ? row : null;
            }
            finally { if (baked) UnityEngine.Object.DestroyImmediate(baked); }
        }

        // Keep the highest detail renderer set. Other levels are alternative
        // representations of the same surface, not additional scene objects.
        static HashSet<Renderer> Alternatives(GameObject root)
        {
            var excluded = new HashSet<Renderer>();
            foreach (var group in root.GetComponentsInChildren<LODGroup>(true))
            {
                if (!group.enabled) continue;
                var levels = group.GetLODs();
                for (int i = 1; i < levels.Length; ++i)
                    excluded.UnionWith(levels[i].renderers);
                if (levels.Length > 0) excluded.ExceptWith(levels[0].renderers);
            }
            return excluded;
        }

        static bool EmitPlacement(GameObject owner, List<Renderer> children, List<Alias> retired,
                                  Action<Row> emit, Action<GameObject, Row> observe)
        {
            var rows = new List<Row>();
            var seen = new HashSet<string>();
            foreach (var renderer in children)
            {
                var mesh = renderer is SkinnedMeshRenderer skin ? skin.sharedMesh :
                    renderer.GetComponent<MeshFilter>()?.sharedMesh;
                var row = Read(renderer, mesh);
                if (row == null || !seen.Add(row.component)) return false;
                row.name = owner.name;
                rows.Add(row);
            }
            if (rows.Count == 1 && children[0].gameObject == owner && !PrefabUtility.IsAnyPrefabInstanceRoot(owner))
            {
                observe?.Invoke(owner, rows[0]);
                emit(rows[0]);
                return true;
            }
            string token = Token(owner);
            if (token == null) return false;
            var world = new float[16];
            var matrix = owner.transform.localToWorldMatrix;
            for (int i = 0; i < world.Length; ++i) world[i] = matrix[i];
            if (!Array.TrueForAll(world, Finite) || !Finite(matrix.determinant) || Mathf.Abs(matrix.determinant) < 1e-30f)
                return false;
            if (retired != null) rows[0].retired = retired.ToArray();
            observe?.Invoke(owner, new Row { @object = token, component = "instance1544", asset = token });
            foreach (var row in rows)
            {
                row.group = token;
                row.groupWorld = world;
                row.groupCount = rows.Count;
                emit(row);
            }
            return true;
        }

        // False also covers an unloaded or dirty scene. Individual valid observations
        // still update references, but omission must never retire a saved placement.
        public static bool Capture(Scene scene, Action<Row> emit, Action<GameObject, Row> observe = null, Action skip = null)
        {
            if (!scene.IsValid() || !scene.isLoaded || string.IsNullOrEmpty(scene.path) ||
                EditorSceneManager.IsPreviewScene(scene) || EditorApplication.isPlayingOrWillChangePlaymode ||
                PrefabStageUtility.GetCurrentPrefabStage() != null || emit == null) return false;
            bool complete = !scene.isDirty;
            foreach (var root in scene.GetRootGameObjects())
            {
                var alternatives = Alternatives(root);
                var placements = new Dictionary<GameObject, List<Renderer>>();
                var retired = new Dictionary<GameObject, List<Alias>>();
                foreach (var renderer in root.GetComponentsInChildren<Renderer>(true))
                {
                    if (!(renderer is MeshRenderer || renderer is SkinnedMeshRenderer) ||
                        Generated(renderer.transform)) continue;
                    // Empty slots and generated components (e.g. TextMeshPro)
                    // have no persistent source mesh. Keep eligible siblings.
                    var source = renderer is SkinnedMeshRenderer skin ? skin.sharedMesh :
                        renderer.GetComponent<MeshFilter>()?.sharedMesh;
                    if (!source || !EditorUtility.IsPersistent(source) || source.vertexCount == 0 || source.subMeshCount == 0)
                    {
                        skip?.Invoke();
                        complete = false;
                        continue;
                    }
                    if (AssetDatabase.GetAssetPath(source).StartsWith("Assets/Blendity Live Link/", StringComparison.OrdinalIgnoreCase))
                        continue;
                    var owner = PrefabUtility.GetOutermostPrefabInstanceRoot(renderer.gameObject);
                    if (!owner) owner = renderer.gameObject;
                    if (alternatives.Contains(renderer))
                    {
                        // Old bridges also imported every lower LOD. Include their
                        // precise routes on the replacement, never their triangles.
                        var go = renderer.gameObject;
                        var component = renderer is MeshRenderer ? (Component)go.GetComponent<MeshFilter>() : renderer;
                        var alias = new Alias { @object = Token(go), component = component ? Token(component) : null };
                        if (alias.@object == null || alias.component == null) continue;
                        if (!retired.TryGetValue(owner, out var aliases))
                            retired.Add(owner, aliases = new List<Alias>());
                        aliases.Add(alias);
                        continue;
                    }
                    if (!placements.TryGetValue(owner, out var parts))
                        placements.Add(owner, parts = new List<Renderer>());
                    parts.Add(renderer);
                }
                foreach (var item in placements)
                {
                    try
                    {
                        retired.TryGetValue(item.Key, out var aliases);
                        if (EmitPlacement(item.Key, item.Value, aliases, emit, observe)) continue;
                    }
                    catch (UnityException) { /* Keep the previous complete placement. */ }
                    skip?.Invoke();
                    complete = false;
                }
            }
            return complete && scene.isLoaded && !scene.isDirty;
        }
    }
}
