// SPDX-License-Identifier: GPL-2.0-or-later
// Staged only in a fresh disposable project. The normal client pumps every frame.
using System;
using System.Collections;
using System.IO;
using System.Linq;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using Client = Blendity.LiveLink.LiveLinkClient;

namespace Blendity.LiveLink
{
    public sealed partial class LiveLinkApplier
    {
        public static class Checker1413
        {
            static string root;
            static IEnumerator trial;
            static double deadline;

            static void Require(bool condition, string detail)
            {
                if (!condition) throw new InvalidOperationException(detail + " " + Client.Status + " " + Client.Applier?.Report);
            }

            [InitializeOnLoadMethod]
            static void DisableDiscovery()
            {
                if (Application.isBatchMode && Environment.GetEnvironmentVariable("CHECKER1413") +
                    "/project/Assets" == Application.dataPath) Client.Hold();
            }

            public static void Run()
            {
                root = Environment.GetEnvironmentVariable("CHECKER1413");
                Require(Application.isBatchMode && root + "/project/Assets" == Application.dataPath &&
                    File.Exists(root + "/permit") && !Client.Busy, "wrong scratch project");
                File.Move(root + "/permit", root + "/started");
                Client.Hold();
                deadline = EditorApplication.timeSinceStartup + 240;
                trial = Cases();
                EditorApplication.update += Tick;
            }

            static void Tick()
            {
                try
                {
                    Require(EditorApplication.timeSinceStartup < deadline, "checker timeout");
                    if (trial.MoveNext()) return;
                    EditorApplication.update -= Tick;
                    EditorApplication.Exit(0);
                }
                catch (Exception error)
                {
                    Debug.LogException(error);
                    EditorApplication.update -= Tick;
                    Client.Hold();
                    EditorApplication.Exit(1);
                }
            }

            static void Geometry(Mesh mesh, bool baked)
            {
                Require(mesh.vertexCount == 6 && mesh.subMeshCount == 1 &&
                    mesh.triangles.SequenceEqual(new[] {0,2,1,3,5,4}), "mirrored split indices");
                var positions = new[] { Vector3.zero, Vector3.right, new Vector3(1,1,0), Vector3.up };
                var ids = new[] {0,2,1,0,3,2};
                var uv = new[] { Vector2.zero, Vector2.right, Vector2.one, Vector2.right };
                Require(mesh.vertices.SequenceEqual(ids.Select(i => positions[i])) &&
                    mesh.normals.SequenceEqual(Enumerable.Repeat(Vector3.forward, 6)) &&
                    mesh.uv.SequenceEqual(ids.Select(i => uv[i])), "positions, normals or UV0");
                Require(baked ? mesh.uv2.SequenceEqual(ids.Select((i, corner) =>
                    new Vector2(.125f + positions[i].x * .5f, .25f + positions[i].y * .5f + (corner >= 3 ? .125f : 0f)))) :
                    mesh.uv2.Length == 0, "UV2");
            }

            static Vector2[] RestoreEdit(Vector2[] observed, Vector2[] clean)
            {
                Require(observed.Length == clean.Length && observed[0].Equals(Vector2.one) &&
                    observed.Skip(1).SequenceEqual(clean.Skip(1)), "rejection changed UV0");
                observed[0] = clean[0];
                return observed;
            }

            static IEnumerator Cases()
            {
                foreach (var mode in new[] {"asset", "ordinary", "retry"})
                {
                    EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
                    Require(Client.Connect(int.Parse(File.ReadAllText(root + "/started"))), "connect");
                    while (Client.Busy && !Client.Connected) yield return null;
                    var a = Client.Applier;
                    Require(a != null && a.scope == null, "must be unpaired");
                    Mesh original = null;
                    Material prior = null;
                    string guid = null;
                    Vector2[] clean = null;
                    var order = mode == "asset" ? new[] {"bulk", "mesh", "chart"} :
                        mode == "ordinary" ? new[] {"mesh", "bulk", "chart"} :
                        new[] {"mesh", "reject", "bulk", "chart"};
                    foreach (var step in order)
                    {
                        string path = root + "/" + mode + "-" + step;
                        while (!File.Exists(path)) { Require(Client.Connected, step); yield return null; }
                        var fields = File.ReadAllText(path).Split(' ');
                        int count = int.Parse(fields[0]);
                        long id = long.Parse(fields[1]);
                        ulong revision = ulong.Parse(fields[2]);
                        while (Client.Messages < count) { Require(Client.Connected, step); yield return null; }
                        Require(Client.Messages == count && Client.Applier == a && a.Bound && a.Scene == "checker" &&
                            a.Session == mode && a.scope == null && a.Objects.Count == 1 && a.Objects[id], step);
                        var go = a.Objects[id];
                        var mesh = go.GetComponent<MeshFilter>().sharedMesh;
                        var renderer = go.GetComponent<MeshRenderer>();
                        var link = go.GetComponent<BlendityLink>();
                        Require(mesh && link.Id == id && EditorUtility.IsPersistent(mesh) &&
                            a.appliedMeshes[id] == mesh && renderer.sharedMaterials.Length == 1, "ownership");
                        string current = AssetDatabase.AssetPathToGUID(AssetDatabase.GetAssetPath(mesh));
                        if (guid == null) { original = mesh; guid = current; }
                        Require(mesh == original && current.Length == 32 && current == guid &&
                            link.MeshAssetGuid(0) == guid, "mesh replaced");
                        if (step == "reject")
                        {
                            Require(a.Report.Contains("Await matching static geometry") && a.assetRevision == 0 &&
                                !a.assignments.ContainsKey(id) && renderer.sharedMaterial == prior,
                                "rejection changed local data");
                            mesh.uv = RestoreEdit(mesh.uv, clean);
                        }
                        else Require(a.Report == "" && a.assetRevision == revision, step);
                        Geometry(mesh, step == "chart");
                        if (step == "mesh")
                        {
                            Require(a.topology.ContainsKey(id), "ordinary mesh ignored");
                            if (mode == "retry")
                            {
                                clean = mesh.uv;
                                var edited = mesh.uv;
                                edited[0] = Vector2.one;
                                mesh.uv = edited;
                                prior = renderer.sharedMaterial;
                            }
                        }
                        if (step == "bulk")
                            Require(revision > 0 && a.assignments.ContainsKey(id) && renderer.sharedMaterial &&
                                a.instances[a.assignments[id].Keys.Single()] == renderer.sharedMaterial, "asset missing");
                        if (a.assignments.TryGetValue(id, out var assignment))
                        {
                            var cached = a.instances[assignment.Keys.Single()];
                            Debug.Log($"Checker1413 {mode} {step} materialPresent={(bool)renderer.sharedMaterial} " +
                                $"matchesReusable={renderer.sharedMaterial == cached}");
                        }
                        if (step == "chart")
                            Require(link.BakedPage && link.BakedMesh == mesh && a.assignments.ContainsKey(id), "chart missing");
                        File.WriteAllText(path + ".tmp", guid);
                        File.Move(path + ".tmp", path + ".ok");
                    }
                    Client.Hold();
                }
            }
        }
    }

    public static class CheckerEntry1413
    {
        public static void Run() => LiveLinkApplier.Checker1413.Run();
    }
}
