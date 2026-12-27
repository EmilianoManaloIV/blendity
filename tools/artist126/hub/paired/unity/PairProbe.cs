// SPDX-License-Identifier: GPL-2.0-or-later
// Compiled only in the embedded disposable package. No inbound commands in the local cases.
using System;
using System.Collections;
using System.IO;
using System.Linq;
using System.Net;
using System.Net.Sockets;
using System.Text;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
#if UNITY_6000_5_OR_NEWER
using RecordedId = System.UInt64;
#else
using RecordedId = System.Int32;
#endif
using Client = Blendity.LiveLink.LiveLinkClient;

namespace Blendity.LiveLink
{
    public static class PairEntry
    {
        public static void Run() => LiveLinkApplier.PairProbe.Start();
    }

    public sealed partial class LiveLinkApplier
    {
        internal static class PairProbe
        {
            [Serializable] class Permit { public bool sameUpdate = false; public string token = "", project = ""; }
            [Serializable] class Info { public string pair126 = "", run = "", mode = ""; public int port = 0; }
            [Serializable] class Proof
            {
                public int pid = System.Diagnostics.Process.GetCurrentProcess().Id, days;
                public string token = local, run, pair, revision, session, state, bundle, destination;
                public long[] owners;
                public string[] room, assets, events;
                public Removal[] deletions;
                public bool sameUpdate;
            }

            const string Room = "Assets/Room.unity", Cases = "Assets/Cases.unity";
            const string Pair = "fixture/local/cases";
            static readonly string dir = Environment.GetEnvironmentVariable("ROOM126_DIR");
            static readonly string local = Environment.GetEnvironmentVariable("PAIR126_LOCAL");
            static readonly string phase = Environment.GetEnvironmentVariable("PAIR126_PHASE");
            static IEnumerator steps;
            static double deadline;
            static TcpListener listener;
            static TcpClient sink;
            static StreamReader replies;
            static string FileAt(string name) => Path.Combine(dir, name);
            static T Read<T>(string name) => JsonUtility.FromJson<T>(File.ReadAllText(FileAt(name)));
            static void Check(bool ok, string reason)
            {
                if (!ok) throw new InvalidOperationException(reason);
            }

            static void Write(string name, Proof proof)
            {
                File.WriteAllText(FileAt(name + ".part"), JsonUtility.ToJson(proof));
                File.Move(FileAt(name + ".part"), FileAt(name));
            }

            internal static void Start()
            {
                Client.Hold();
                steps = Trial();
                deadline = EditorApplication.timeSinceStartup + 180;
                EditorApplication.update += Tick;
            }

            static void Tick()
            {
                try
                {
                    if (EditorApplication.timeSinceStartup >= deadline)
                        throw new TimeoutException("Timeout " + (active == null ? Client.Status : State()));
                    if (steps.MoveNext()) return;
                    Finish(0);
                }
                catch (Exception e) { Debug.LogException(e); Finish(1); }
            }

            static void Finish(int code)
            {
                EditorApplication.update -= Tick;
                ObjectChangeEvents.changesPublished -= Trace;
                Client.Hold();
                sink?.Close();
                listener?.Stop();
                EditorApplication.Exit(code);
            }

            static void Save(string path)
            {
                Check(EditorSceneManager.SaveScene(SceneManager.GetActiveScene(), path), "save " + path);
                AssetDatabase.SaveAssets();
            }

            static void CheckReloadScene(string path)
            {
                var scene = SceneManager.GetActiveScene();
                Check(scene.path == path && !scene.isDirty, "Expected clean reload of " + path);
            }

            static void New(string path, string pair)
            {
                Check(!File.Exists(path), "existing scene");
                EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
                Save(path);
                Check(SceneKey() != "" && !EditorPrefs.HasKey(SceneKey()), "existing pairing");
                EditorPrefs.SetString(SceneKey(), pair);
            }

            static string Fingerprint(NativeMesh mesh) => mesh.guid + ":" +
                RecoveryBundle.Digest(mesh.Path) + ":" + RecoveryBundle.Digest(mesh.Path + ".meta");

            static void Capture(LiveLinkApplier a, Proof proof)
            {
                proof.owners = a.Objects.Keys.OrderBy(id => id).ToArray();
                foreach (long id in proof.owners) a.CheckOwner(id);
                var rows = a.NativeInventory();
                proof.room = new long[] { 10, 20, 30 }.Select(id =>
                {
                    var go = a.Objects[id];
                    string guid = go.GetComponent<BlendityLink>().MeshAssetGuid(0);
                    var row = rows.Single(r => r.guid == guid && r.owner == id && r.level == 0);
                    Check(a.Imported(row) && OwnMesh(go) == AssetDatabase.LoadMainAssetAtPath(row.Path)
                        && OwnMesh(go).vertexCount >= 3, "unowned room mesh " + id);
                    return Fingerprint(row);
                }).ToArray();
            }

            static IEnumerator Trial()
            {
                Check(Application.isBatchMode && Guid.TryParseExact(local, "N", out _) &&
                    (phase == "first" || phase == "reload"), "local permit required");
                string permit = phase + ".permit";
                var p = Read<Permit>(permit);
                Check(p.token == local && Application.dataPath == p.project + "/Assets" &&
                    p.project == FileAt("room/unity").Replace('\\', '/'), "wrong project");
                File.Move(FileAt(permit), FileAt(permit + ".used"));
                bool first = phase == "first";
                var proof = new Proof { sameUpdate = p.sameUpdate, deletions = new Removal[first ? 2 : 1] };
                if (first)
                {
                    Write("waiting", proof);
                    while (!File.Exists(FileAt("connect.json"))) yield return null;
                    var info = Read<Info>("connect.json");
                    Check(info.mode == "protect", "unexpected mode");
                    New(Room, info.pair126);
                    Check(Client.Connect(info.port), "connect");
                    while (Client.Busy && (Client.Applier?.catalogRevision == null ||
                        !Client.Drained(Client.Applier))) yield return null;
                    var live = Client.Applier;
                    Check(live != null && live.Current() && live.scope.Mode == "protect" &&
                        live.participants.SetEquals(live.Objects.Keys), "live ready " + Client.Status);
                    Save(Room);
                    var capture = new Proof { run = info.run, pair = live.scope.Pair, days = live.days,
                        revision = live.catalogRevision, session = live.Session };
                    Capture(live, capture);
                    Client.Hold();
                    Write("live.json", capture);
                    New(Cases, Pair);
                }
                else
                {
                    EditorSceneManager.OpenScene(Room);
                    var offline = new LiveLinkApplier();
                    offline.Hello();
                    Capture(offline, proof);
                    offline.CloseReceiver();
                    CheckReloadScene(Room);
                    EditorSceneManager.OpenScene(Cases);
                    CheckReloadScene(Cases);
                }
                Check(EditorPrefs.GetString(SceneKey()) == Pair && !Client.Busy, "wrong local scene");
                // This listener only reads. Scripted frames enter Apply directly, as in ProjectSyncTests.
                listener = new TcpListener(IPAddress.Loopback, 0);
                listener.Start();
                int port = ((IPEndPoint)listener.LocalEndpoint).Port;
                for (int i = first ? 0 : 3; i <= (first ? 2 : 3); ++i)
                {
                    Check(Client.Connect(port), "local connect");
                    while (Client.Busy && !Client.Connected) yield return null;
                    Check(Client.Connected && listener.Pending(), "local hello " + Client.Status);
                    sink = listener.AcceptTcpClient();
                    sink.ReceiveTimeout = 2000;
                    replies = new StreamReader(sink.GetStream());
                    Check(replies.ReadLine().Contains(Pair), "local pairing");
                    var a = Client.Applier;
                    if (!first)
                        Check(a.Objects.Count == 1 && a.Objects[71] && a.Unlinked(72), "saved local state");
                    string mode = first ? "protect" : "two_way";
                    string peer = "'peer':'" + a.Peer + "','session':'" + (first ? "trial" + i : "reload") + "'";
                    string scopeFields = peer + ",'project':'fixture','branch':'local','scene':'cases','mode':'" + mode + "'";
                    void Frame(string fields)
                    {
                        var stream = new LiveLinkStream();
                        byte[] data = Encoding.UTF8.GetBytes(("{" + fields + "}\n").Replace('\'', '"'));
                        stream.Feed(data, data.Length);
                        a.Apply(stream.Next());
                    }
                    Frame("'t':'ll125','v':1,'ready':true,'scene':'cases'," + peer);
                    Frame("'t':'sync126'," + scopeFields);
                    int count = first ? 5 : 2;
                    Frame("'t':'sync','objects':" + count);
                    // The interrupted replay can leave objects in the scene across reconnect.
                    // Reserve 71 for real same-update creation in the comparison run.
                    if (p.sameUpdate && i == 1)
                        Check(!a.Objects.ContainsKey(71), "comparison leaf already present");
                    int start = p.sameUpdate && i == 0 ? 72 : 71;
                    for (int id = start; id < 71 + count; ++id)
                        Frame("'t':'object','kind':'mesh','name':'Leaf" + id + "','id':" + id);
                    if (i == 0)
                    {
                        Check(!a.Current() && !EditorPrefs.HasKey(a.journal + "inventory"), "partial ready");
                        Client.Hold();
                        Check(replies.ReadLine() == null, "partial receipt");
                        sink.Close();
                        continue;
                    }
                    Frame("'t':'sync_end'");
                    void Inventory(int revision, int size)
                    {
                        string ids = string.Join(",", Enumerable.Range(71, size).Select(id => "'" + id + "'"));
                        Frame("'t':'inventory126','catalog126':1,'retention_days':7,'revision':'" + revision +
                            "','objects':[" + ids + "]," + scopeFields);
                        Check(a.Current() && a.days == 7 && !EditorPrefs.GetBool(a.Authority, false) &&
                            replies.ReadLine().Contains("\"action\":\"ready\""), "local ready");
                    }
                    Inventory(first ? i : 5, count);
                    if (i == 1)
                    {
                        foreach (int id in new[] { 71, 72 })
                        {
                            var removal = Remove(a, id, proof, p.sameUpdate && id == 71);
                            while (removal.MoveNext()) yield return null;
                        }
                        Check(a.MissingNow(71) && a.MissingNow(72), "protected removals changed");
                        Check(a.scope.Mode == "protect" && sink.Available == 0, "unexpected request");
                        EditorPrefs.SetBool(a.PendingRemovalKey + ".71", true);
                        EditorPrefs.SetBool(a.journal + "72.unlink", true);
                    }
                    else
                    {
                        Check(a.Objects[71] && a.Unlinked(72) && !a.Objects.ContainsKey(72) &&
                            !EditorPrefs.HasKey(a.PendingRemovalKey + ".71") &&
                            EditorPrefs.GetString(a.journal + "71.event") == "1" &&
                            EditorPrefs.GetString(a.journal + "72.event") == "1", "Restore/Unlink");
                        if (first)
                        {
                            Seed(a);
                            for (int id = 73; id <= 75; ++id)
                            {
                                Frame("'t':'delete','id':" + id + ",'mode':'protect'," + peer +
                                    ",'revision126':{'type':'revision126','project':'fixture','branch':'local'," +
                                    "'scene':'cases','object':'" + id + "','component':'root','asset':''," +
                                    "'op':'delete','revision':'3'}");
                                DestroyLeaf(a, id);
                            }
                            Save(Cases);
                            Inventory(4, 2);
                            Recovery(a, proof, true);
                        }
                        else
                        {
                            CheckReloadScene(Cases);
                            Recovery(a, proof, false);
                            var removal = Remove(a, 71, proof, false);
                            while (removal.MoveNext()) yield return null;
                            Check(a.scope.Mode == "two_way" && sink.Available == 0 && local == p.token &&
                                Client.Drained(a) && a.Submit("reverse", 71), "local request");
                            a.requested = 71;
                            string reverse = replies.ReadLine();
                            a.InvalidateCatalog();
                            proof.events = new[] { reverse, replies.ReadLine() };
                            Check(!a.Current() && a.requested == 0, "cancel");
                        }
                    }
                    Client.Hold();
                    Check(replies.ReadLine() == null, "unexpected traffic");
                    sink.Close();
                }
                Write(phase + ".json", proof);
            }

            [Serializable] class Removal
            {
                public int owner, matches;
                public RecordedId instance, observed;
                public string session, revision, before, after;
            }

            // Keep the full native identifier in the numeric evidence fields.
#if UNITY_6000_5_OR_NEWER
            static EntityId NativeId(UnityEngine.Object obj) => obj.GetEntityId();
            static RecordedId RecordId(EntityId id) => EntityId.ToULong(id);
#else
            static int NativeId(UnityEngine.Object obj) => obj.GetInstanceID();
            static RecordedId RecordId(int id) => id;
#endif

            static Removal active;
            static LiveLinkApplier watched;
            static double started;
            static string counter, pending;
            static string State()
            {
                var a = watched;
                a.removals.TryGetValue(active.owner, out var removal);
                return $"PairRemoval phase={phase} leaf={active.owner} instance={active.instance} " +
                    $"session={active.session} revision={active.revision} elapsed={EditorApplication.timeSinceStartup - started:F4} " +
                    $"status={Client.Status} connected={Client.Connected} same={Client.Applier == a} current={a.Current()} " +
                    $"pending={EditorPrefs.GetString(pending)} removal={removal} before={active.before} " +
                    $"counter={EditorPrefs.GetString(counter, "0")} matches={active.matches} nextPoll={a.nextCheck:F4} " +
                    $"now={EditorApplication.timeSinceStartup:F4} updating={EditorApplication.isUpdating} " +
                    $"compiling={EditorApplication.isCompiling} alive={a.Objects.TryGetValue(active.owner, out var go) && go}";
            }

            static void Trace(ref ObjectChangeEventStream changes)
            {
                for (int i = 0; i < changes.length; i++)
                {
                    if (changes.GetEventType(i) != ObjectChangeKind.DestroyGameObjectHierarchy) continue;
                    changes.GetDestroyGameObjectHierarchyEvent(i, out var change);
#if UNITY_6000_5_OR_NEWER
                    var observed = RecordId(change.entityId);
#else
                    var observed = RecordId(change.instanceId);
#endif
                    if (observed == active.instance)
                    {
                        active.observed = observed;
                        active.matches++;
                    }
                    Debug.Log($"destroy id={observed} index={i}/{changes.length} " + State());
                }
            }

            // Pure decision for offline controls. A missing object alone can never advance the trial.
            internal static string Decision(bool valid, bool pendingChoice, bool alive, double elapsed,
                int matches, string before, string expected, string persisted, string removal, bool missing)
            {
                if (pendingChoice) return "pending local choice";
                if (!valid) return "lost session or inventory";
                if (alive) return "still present or undone";
                if (elapsed >= 5) return matches == 0 ? "missing destruction event" : "missing durable receipt";
                if (matches > 1 || persisted != before && persisted != expected ||
                    removal != null && (removal != expected || persisted != expected)) return "ambiguous receipt";
                if (matches == 1 && removal == expected)
                    return missing ? "accepted" : "restored or conflicting owner";
                return "waiting";
            }

            static IEnumerator Remove(LiveLinkApplier a, int id, Proof proof, bool immediate)
            {
                watched = a;
                started = EditorApplication.timeSinceStartup;
                counter = a.journal + id + ".event";
                pending = a.PendingRemovalKey;
                var key = NativeId(a.Objects[id]);
                var row = active = new Removal { owner = id, instance = RecordId(key),
                    session = a.Session, revision = a.catalogRevision, before = EditorPrefs.GetString(counter, "0") };
                bool first = phase == "first";
                string expected = first ? "1" : "2";
                string inventory = a.inventoryReceipt;
                bool Valid() => Client.Connected && Client.Applier == a && a.Current() &&
                    a.Session == row.session && a.catalogRevision == row.revision && a.inventoryReceipt == inventory &&
                    a.scope.Pair == Pair && a.scope.Mode == (first ? "protect" : "two_way") &&
                    a.liveOwners.TryGetValue(key, out var owner) && owner == id &&
                    a.participants.Contains(id) && !a.Unlinked(id) && !a.Deleted(id);
                Debug.Log("baseline " + State());
                if (!immediate)
                {
                    // The reload baseline is already on disk. Resaving can serialize new lighting.
                    if (first && id == 71) Save(Cases);
                    double previous = a.nextCheck;
                    do
                    {
                        yield return null;
                        if (!Valid() || EditorApplication.timeSinceStartup - started >= 5)
                            throw new InvalidOperationException("baseline poll failed " + State());
                    } while (previous == a.nextCheck);
                }
                if (!first) CheckReloadScene(Cases);
                Check(Valid() && a.Objects[id] && RecordId(NativeId(a.Objects[id])) == row.instance &&
                    !a.removals.ContainsKey(id) && !EditorPrefs.HasKey(pending) &&
                    row.before == (first ? "0" : "1") && EditorPrefs.GetString(counter, "0") == row.before,
                    "unsafe baseline " + State());
                started = EditorApplication.timeSinceStartup;
                double poll = a.nextCheck;
                ObjectChangeEvents.changesPublished += Trace;
                Debug.Log("undo destroy " + State());
                DestroyLeaf(a, id);
                while (true)
                {
                    yield return null;
                    if (poll != a.nextCheck)
                    {
                        poll = a.nextCheck;
                        Debug.Log("poll " + State());
                    }
                    a.removals.TryGetValue(id, out var removal);
                    row.after = EditorPrefs.GetString(counter, "0");
                    string result = Decision(Valid(), EditorPrefs.HasKey(pending),
                        !a.Objects.TryGetValue(id, out var go) || go, EditorApplication.timeSinceStartup - started,
                        row.matches, row.before, expected, row.after, removal, row.matches == 1 && a.MissingNow(id));
                    if (result == "waiting") continue;
                    ObjectChangeEvents.changesPublished -= Trace;
                    Check(result == "accepted", result + " " + State());
                    Debug.Log("accepted " + State());
                    proof.deletions[id - 71] = row;
                    active = null;
                    watched = null;
                    yield break;
                }
            }

            static void DestroyLeaf(LiveLinkApplier a, int id)
            {
                Check(Client.Applier == a && a.scope.Pair == Pair, "lost local session");
                var go = a.Objects[id];
                a.CheckOwner(id);
                Check(SceneManager.GetActiveScene().path == Cases && go.name == "Leaf" + id &&
                    go.transform.childCount == 0 && go.scene == SceneManager.GetActiveScene(), "wrong leaf");
                Undo.IncrementCurrentGroup();
                Undo.SetCurrentGroupName("Remove fixture leaf " + id);
                Undo.DestroyObjectImmediate(go);
                Undo.IncrementCurrentGroup();
            }

            static void Seed(LiveLinkApplier a)
            {
                for (int id = 73; id <= 75; ++id)
                {
                    var go = a.Objects[id];
                    var mesh = a.StoreMesh(go, 0, new Mesh { vertices = new[] { Vector3.zero, Vector3.up,
                        Vector3.right }, triangles = new[] { 0, 1, 2 } });
                    go.GetComponent<MeshFilter>().sharedMesh = mesh;
                    if (id == 73)
                    {
                        mesh.name = "Local edit";
                        EditorUtility.SetDirty(mesh);
                        AssetDatabase.SaveAssetIfDirty(mesh);
                    }
                    if (id == 74) new GameObject("User").AddComponent<MeshFilter>().sharedMesh = mesh;
                }
            }

            // Only replay the failed predicate. A different observation can never resume recovery.
            static void Guard(string name, Func<bool> predicate, Func<string> explain)
            {
                string label = "PairRecovery owner=75 phase=" + phase + " guard=" + name;
                bool passed;
                try { passed = predicate(); }
                catch (Exception e) { throw new InvalidOperationException(label + " threw", e); }
                if (passed) return;
                string reason;
                try { reason = explain(); }
                catch (Exception e) { throw new InvalidOperationException(label + " rejected, replay threw", e); }
                throw new InvalidOperationException(label + " rejected, replay=" + reason);
            }

            const string Changed = "rejection not reproduced";

            static string Retirement(LiveLinkApplier a, NativeMesh row)
            {
                string key = a.journal + row.owner + ".";
                if (!a.Current()) return "catalog not current";
                if (!Client.Drained(a)) return "transport not drained";
                if (row.pinned) return "pinned";
                if (row.superseded) return "superseded";
                if (a.participants.Contains(row.owner)) return "participant";
                if (a.Unlinked(row.owner)) return "unlinked";
                if (string.IsNullOrEmpty(row.retired)) return "no retirement";
                if (SyncScope.Number(row.retired) >= SyncScope.Number(a.catalogRevision))
                    return "retired=" + row.retired + " inventory=" + a.catalogRevision;
                if (EditorPrefs.GetString(key + "root") != row.retired + "/delete/root") return "root mismatch";
                if (EditorPrefs.GetString(key + "max") != row.retired) return "max mismatch";
                return EditorPrefs.GetString(a.MeshKey(row.guid)) != JsonUtility.ToJson(row) ? "record mismatch" : Changed;
            }

            static string Import(LiveLinkApplier a, NativeMesh row)
            {
                if (AssetDatabase.GUIDToAssetPath(row.guid) != row.Path) return "path mismatch";
                if (AssetDatabase.AssetPathToGUID(row.Path) != row.guid) return "GUID mismatch";
                if (!(AssetDatabase.LoadMainAssetAtPath(row.Path) is Mesh mesh)) return "missing mesh";
                if (a.meshStale.ContainsKey(mesh)) return "pending mesh";
                if (EditorUtility.IsDirty(mesh)) return "dirty mesh";
                if (!File.Exists(row.Path)) return "missing data";
                if (!File.Exists(row.Path + ".meta")) return "missing meta";
                if (RecoveryBundle.Digest(row.Path) != row.data) return "data digest";
                return RecoveryBundle.Digest(row.Path + ".meta") != row.meta ? "meta digest" : Changed;
            }

            static string Describe(UnityEngine.Object obj)
            {
                string path = AssetDatabase.GetAssetPath(obj);
                string attributes = !string.IsNullOrEmpty(path) && path.StartsWith("Assets/", StringComparison.Ordinal) && File.Exists(path)
                    ? File.GetAttributes(path).ToString() : "unknown";
                return obj.GetType().Name + " id=" + RecordId(NativeId(obj)) + " name=" + obj.name +
                    " path=" + path + " flags=" + obj.hideFlags + " attributes=" + attributes;
            }

            // A flood of dirty defaults must not hide a loaded link or saved dependency.
            sealed class Blockers
            {
                readonly StringBuilder details = new StringBuilder();
                int count;

                public void Add(string reason)
                {
                    if (++count > 8) return;
                    if (details.Length > 0) details.Append(" | ");
                    if (reason.Length > 240) reason = reason.Substring(0, 237) + "...";
                    details.Append(reason.Replace('\r', ' ').Replace('\n', ' '));
                }

                public T[] Inspect<T>(string group, Func<T[]> read)
                {
                    try { return read() ?? throw new InvalidOperationException(); }
                    catch (Exception error)
                    {
                        Add(group + " enumeration failed " + error.GetType().Name);
                        return Array.Empty<T>();
                    }
                }

                public override string ToString() => details.ToString() +
                    (count > 8 ? " (+" + (count - 8) + " omitted)" : "");
            }

            static string Usage(NativeMesh row)
            {
                RecoveryBundle.CheckPath(row.Path);
                RecoveryBundle.CheckPath(row.Path + ".meta");
                var state = new Blockers();
                var links = new Blockers();
                var dirty = new Blockers();
                var files = new Blockers();
                try
                {
                    if (EditorSettings.serializationMode != SerializationMode.ForceText)
                        state.Add("serialization=" + EditorSettings.serializationMode);
                    if (SceneManager.sceneCount != 1) state.Add("scene count=" + SceneManager.sceneCount);
                    var scene = SceneManager.GetActiveScene();
                    if (scene.isDirty) state.Add("dirty scene " + scene.path);
                    if (PrefabStageUtility.GetCurrentPrefabStage() != null) state.Add("prefab stage");
                }
                catch (Exception error) { state.Add("scene inspection failed " + error.GetType().Name); }
                foreach (var link in links.Inspect("link", () => Resources.FindObjectsOfTypeAll<BlendityLink>()))
                {
                    for (int i = 0; i < MaxLevels; ++i)
                    {
                        bool matched = false;
                        try
                        {
                            matched = link.MeshAssetGuid(i) == row.guid;
                            if (matched)
                                links.Add("loaded link level=" + i + " scene=" + link.gameObject.scene.path + " " + Describe(link));
                        }
                        catch (Exception error)
                        {
                            links.Add((matched ? "loaded link" : "link") + " level=" + i +
                                " inspection failed " + error.GetType().Name);
                        }
                    }
                }
                try
                {
                    var mesh = AssetDatabase.LoadMainAssetAtPath(row.Path) as Mesh;
                    if (mesh)
                    {
                        if (EditorUtility.IsDirty(mesh)) state.Add("dirty mesh");
                        if (AssetDatabase.LoadAllAssetsAtPath(row.Path).Length != 1) state.Add("asset count");
                        var scene = SceneManager.GetActiveScene();
                        if (Array.IndexOf(EditorUtility.CollectDependencies(scene.GetRootGameObjects()), mesh) >= 0)
                            state.Add("scene dependency " + scene.path);
                    }
                }
                catch (Exception error) { state.Add("mesh inspection failed " + error.GetType().Name); }
                foreach (var obj in dirty.Inspect("object", () => Resources.FindObjectsOfTypeAll<UnityEngine.Object>()))
                {
                    try
                    {
                        if (obj && EditorUtility.IsPersistent(obj) && EditorUtility.IsDirty(obj) &&
                            !IsDefaultLeaf(obj))
                        {
                            string reason = DirtyReason(obj);
                            if (reason != null) dirty.Add(reason + " " + Describe(obj));
                        }
                    }
                    catch (Exception error) { dirty.Add("object inspection failed " + error.GetType().Name); }
                }
                foreach (string path in files.Inspect("file", () => AssetDatabase.GetAllAssetPaths()))
                {
                    try
                    {
                        if (path == row.Path || AssetDatabase.IsValidFolder(path)) continue;
                        bool asset = path.StartsWith("Assets/", StringComparison.Ordinal);
                        if (!asset && !path.StartsWith("Packages/", StringComparison.Ordinal)) continue;
                        if (Array.IndexOf(AssetDatabase.GetDependencies(path, false), row.Path) >= 0)
                        {
                            files.Add("asset dependency " + path);
                            continue;
                        }
                        if (!asset) continue;
                        switch (Path.GetExtension(path).ToLowerInvariant())
                        {
                            case ".unity": case ".prefab": case ".asset": case ".mat": case ".anim": case ".controller":
                                RecoveryBundle.CheckPath(path);
                                using (var reader = File.OpenText(path))
                                {
                                    string line = reader.ReadLine();
                                    if (line == null || !line.StartsWith("%YAML", StringComparison.Ordinal))
                                    {
                                        files.Add("non-YAML " + path);
                                        break;
                                    }
                                    while ((line = reader.ReadLine()) != null)
                                        if (line.IndexOf(row.guid, StringComparison.OrdinalIgnoreCase) >= 0)
                                        {
                                            files.Add("serialized GUID " + path);
                                            break;
                                        }
                                }
                                break;
                        }
                    }
                    catch (Exception error) { files.Add("file inspection failed " + error.GetType().Name + " " + path); }
                }
                var report = string.Join(" | ", new[] { state, links, dirty, files }
                    .Select(group => group.ToString()).Where(text => text.Length > 0));
                return report.Length == 0 ? Changed : report;
            }

            static void ObserveUsage(string reason, UnityEngine.Object obj)
            {
                // Snapshot in the production call, before the independent replay.
                string detail = reason;
                if (obj)
                {
                    try { detail += " " + Describe(obj); }
                    catch (Exception error) { detail += " description failed " + error.GetType().Name; }
                }
                if (detail.Length > 512) detail = detail.Substring(0, 509) + "...";
                Debug.Log("PairRecovery owner=75 phase=" + phase + " guard=Unused " +
                    (reason == "prior dirty candidate" ? "baseline=" : "decision=") +
                    detail.Replace('\r', ' ').Replace('\n', ' '));
            }

            static void Recovery(LiveLinkApplier a, Proof proof, bool first)
            {
                NativeMesh Row(int id) => a.NativeInventory().Single(r => r.owner == id);
                var row = Row(75);
                Guard("Retired", () => a.Retired(row), () => Retirement(a, row));
                Guard("Imported", () => a.Imported(row), () => Import(a, row));
                if (first) Guard("Unused", () => Unused(row, ObserveUsage), () => Usage(row));
                if (first)
                {
                    // Stop between durable package write and CommitRecovery, then restart Unity.
                    row.package = RecoveryBundle.Pack(row.Path, row.Bundle, row.data, row.meta);
                    row.since = DateTimeOffset.UtcNow.ToUnixTimeSeconds();
                    a.SaveMesh(row);
                    proof.state = "interrupted-restored-unlinked-packed";
                }
                else
                {
                    Check(!row.committed && !string.IsNullOrEmpty(row.package), "missing interrupted transaction");
                    string refusal = null;
                    a.MaintainRecovery((candidate, reason, obj) => {
                        if (candidate.guid != row.guid) return;
                        ObserveUsage(reason, obj);
                        if (reason != "prior dirty candidate") refusal = reason;
                    });
                    var offered = a.available.Single(r => r.guid == row.guid);
                    row = Row(75);
                    if (offered.cleanupDeferred)
                    {
                        Check(!string.IsNullOrEmpty(refusal) && !row.committed && a.Imported(row) &&
                            a.Retired(row), "unproven deferral");
                        a.KeepOriginal(offered);
                        Check(Row(75).superseded && !Row(75).committed, "unexpected removal");
                        proof.state = "retained-pinned-reverse-cancel";
                    }
                    else
                    {
                        Check(refusal == null && row.committed && Vacant(row), "retry did not commit");
                        a.RestoreNative(row);
                        proof.state = "committed-pinned-reverse-cancel";
                    }
                    Check(Row(75).pinned && a.Imported(row), "native restore");
                }
                var edited = Row(73);
                var shared = Row(74);
                Check(a.Retired(edited) && a.Retired(shared) && !a.Imported(edited) &&
                    AssetDatabase.LoadMainAssetAtPath(edited.Path).name == "Local edit" &&
                    a.Imported(shared) && GameObject.Find("User").GetComponent<MeshFilter>().sharedMesh ==
                    AssetDatabase.LoadMainAssetAtPath(shared.Path) && !Unused(shared) &&
                    string.IsNullOrEmpty(edited.package) && string.IsNullOrEmpty(shared.package), "lost local data");
                proof.destination = "unity_" + Hash128.Compute(a.localKey);
                proof.bundle = RecoveryBundle.Digest(row.Bundle);
                proof.assets = new[] { Fingerprint(edited), Fingerprint(shared), Fingerprint(row) };
            }
        }
    }
}
