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
            [Serializable] class Permit { public string token = "", project = ""; }
            [Serializable] class Info { public string pair126 = "", run = "", mode = ""; public int port = 0; }
            [Serializable] class Proof
            {
                public int pid = System.Diagnostics.Process.GetCurrentProcess().Id, days;
                public string token = local, run, pair, revision, session, state, bundle, destination;
                public long[] owners;
                public string[] room, assets, events;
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
                    Check(EditorApplication.timeSinceStartup < deadline, "Timeout " + Client.Status);
                    if (steps.MoveNext()) return;
                    Finish(0);
                }
                catch (Exception e) { Debug.LogException(e); Finish(1); }
            }

            static void Finish(int code)
            {
                EditorApplication.update -= Tick;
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
                var proof = new Proof();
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
                    EditorSceneManager.OpenScene(Cases);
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
                    for (int id = 71; id < 71 + count; ++id)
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
                        yield return null; // Let the client poll the intact scene before local edits.
                        foreach (int id in new[] { 71, 72 })
                        {
                            DestroyLeaf(a, id);
                            while (!a.MissingNow(id)) yield return null;
                        }
                        Check(a.scope.Mode == "protect" && sink.Available == 0, "unexpected request");
                        EditorPrefs.SetBool(a.PendingRemovalKey + ".71", true);
                        EditorPrefs.SetBool(a.journal + "72.unlink", true);
                    }
                    else
                    {
                        Check(a.Objects[71] && a.Unlinked(72) && !a.Objects.ContainsKey(72) &&
                            !EditorPrefs.HasKey(a.PendingRemovalKey + ".71"), "Restore/Unlink");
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
                            if (SceneManager.GetActiveScene().isDirty) Save(Cases);
                            Recovery(a, proof, false);
                            yield return null;
                            DestroyLeaf(a, 71);
                            while (!a.MissingNow(71)) yield return null;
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

            static void DestroyLeaf(LiveLinkApplier a, int id)
            {
                Check(Client.Applier == a && a.scope.Pair == Pair, "lost local session");
                var go = a.Objects[id];
                a.CheckOwner(id);
                Check(SceneManager.GetActiveScene().path == Cases && go.name == "Leaf" + id &&
                    go.transform.childCount == 0 && go.scene == SceneManager.GetActiveScene(), "wrong leaf");
                Undo.DestroyObjectImmediate(go);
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

            static void Recovery(LiveLinkApplier a, Proof proof, bool first)
            {
                NativeMesh Row(int id) => a.NativeInventory().Single(r => r.owner == id);
                var row = Row(75);
                Check(a.Retired(row) && a.Imported(row) && Unused(row), "private mesh not eligible");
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
                    a.MaintainRecovery();
                    row = Row(75);
                    Check(row.committed && Vacant(row), "retry did not commit");
                    a.RestoreNative(row);
                    Check(Row(75).pinned && a.Imported(row), "native restore");
                    proof.state = "committed-pinned-reverse-cancel";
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
