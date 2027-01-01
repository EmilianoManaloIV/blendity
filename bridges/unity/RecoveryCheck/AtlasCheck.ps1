# SPDX-License-Identifier: GPL-2.0-or-later
# 1658. A unique mesh may be written despite its own dependency and the current
# scene. A different target, a prefab, or a second scene must protect it.
# Compare mixed ownership against each source independently, including a
# reference at the end of a large project. Count dependency calls and check
# that every non-target is covered by batches. Empty and unchanged imports
# must skip scanning. Failed enumeration or dependency lookup must refuse
# writes. Repeat with changed dependencies to catch stale results. Check
# cleanup separately and inspect timing markers. Native latency needs Unity.
$ErrorActionPreference = 'Stop'
$editor = Join-Path $PSScriptRoot '../com.blendity.livelink/Editor'
function Source($name) {
    $path = Join-Path $editor "$name.cs"
    Write-Host "$name $((Get-FileHash -LiteralPath $path).Hash)"
    Get-Content -LiteralPath $path -Raw
}
function Slice($source, $start, $end) {
    $first = $source.IndexOf($start, [StringComparison]::Ordinal)
    if ($first -lt 0) { throw "Missing $start" }
    $last = $source.IndexOf($end, $first, [StringComparison]::Ordinal)
    if ($last -lt 0) { throw "Missing $end" }
    $source.Substring($first, $last - $first)
}

$bulk = Source LiveLinkBulk
$recovery = Source LiveLinkRecovery
$world = Source LiveLinkWorld
$require = Slice $bulk 'static void RequireBulk(' 'static ulong BulkId('
$queries = Slice $recovery 'static HashSet<string> ExternalDependencies(' 'bool LocalMeshOwnersMatch('
$slot = Slice $world 'NativeMesh CheckedMeshSlot(' 'internal static bool CanRestoreMissingSlot('
$select = Slice $bulk 'var existing = mesh.uv2;' 'undo.Add(link);'
$preflight = Slice $bulk 'long validationMs = ' 'var oldBindings = '
$log = Slice $bulk 'long totalMs = clock.ElapsedMilliseconds;' ');'
if ($bulk.IndexOf($preflight) -ge $bulk.IndexOf('StagePage(record.Key') -or
    $bulk.IndexOf('StagePage(record.Key') -lt 0) { throw 'Expected ownership before staging' }
foreach ($phase in 'geometry','validation','dependencies','ownership','undo','stage','apply','persist') {
    if (!$log.Contains("$phase={")) { throw "Missing atlas timer $phase" }
}

# The query, its caller, and the managed-slot check below come from the editor.
# Supply only the object identities, UVs, local ownership verdict and database.
$test = @"
using System;
using System.Collections.Generic;
using System.Linq;
using System.Diagnostics;

public class AtlasCheck
{
    const string Scene = "Assets/Main.unity", Other = "Assets/Copy.unity";
    const string A = "Assets/A.asset", B = "Assets/B.asset", C = "Assets/C.asset";
    const string Prefab = "Assets/House.prefab", Folder = "Assets/Folder";
    static int checks;
    static void Check(bool ok, string description)
    {
        if (!ok) throw new Exception(description);
        checks++;
    }

    class GameObject
    {
        public (string path, int id) scene = (Scene, 0);
    }
    class Root { public GameObject gameObject = new GameObject(); }
    class BlendityLink
    {
        public long Id;
        public bool BakedPage = true;
        public GameObject gameObject = new GameObject();
        public long MeshAssetGuid(int level) => Id;
    }
    class NativeMesh
    {
        public long owner;
        public int level = 0;
        public bool superseded = false;
    }
    class Mesh
    {
        public string path;
        public int[] uv2 = { 1, 2 };
        public bool local = true;
        public static implicit operator bool(Mesh mesh) => mesh != null;
    }
    static class AssetDatabase
    {
        public static Dictionary<string,string[]> graph = new Dictionary<string,string[]>();
        public static List<string> single = new List<string>();
        public static List<string[]> batches = new List<string[]>();
        public static int scans;
        public static bool missingPaths;
        public static string fault;
        public static string GetAssetPath(Mesh mesh) => mesh.path;
        public static bool IsValidFolder(string path) => path == Folder;
        public static string[] GetAllAssetPaths()
        {
            scans++;
            return missingPaths ? null : graph.Keys.ToArray();
        }
        static string[] Direct(string path)
        {
            if (path == fault) throw new InvalidOperationException("Database failure");
            return graph[path];
        }
        public static string[] GetDependencies(string path, bool recursive)
        {
            if (recursive) throw new Exception("Expected direct dependencies");
            single.Add(path);
            return Direct(path);
        }
        public static string[] GetDependencies(string[] paths, bool recursive)
        {
            if (recursive || paths.Length == 0) throw new Exception("Expected nonempty direct batch");
            batches.Add(paths);
            var union = new HashSet<string>();
            foreach (var path in paths)
            {
                var dependencies = Direct(path);
                if (dependencies == null) return null;
                union.UnionWith(dependencies);
            }
            return union.ToArray();
        }
    }

    object scope = new object();
    Root root = new Root();
    NativeMesh ReadMesh(long id) => new NativeMesh { owner = id };
    bool LocalMeshOwnersMatch(NativeMesh row, GameObject go, Mesh mesh, bool reconnect, bool allowRename)
        => mesh.local;
    void RestoreSavedSlot(BlendityLink link, NativeMesh row, Mesh mesh, Lazy<HashSet<string>> dependencies)
        => throw new Exception("Unexpected recovery");

    $require
    $queries
    $slot

    int Admit(string[] paths, bool changedUV = true, bool split = false, bool local = true)
    {
        var clock = Stopwatch.StartNew();
        var writes = new Dictionary<long, (BlendityLink link, Mesh mesh)>();
        var changed = new Dictionary<long, NativeMesh>();
        var splits = new Dictionary<long, bool>();
        for (long id = 0; id < paths.Length; id++)
        {
            var mesh = new Mesh { path = paths[id], local = local };
            var link = new BlendityLink { Id = id };
            var target = new { UV = changedUV ? new[] { 2, 1 } : mesh.uv2.ToArray() };
            if (split) splits.Add(id, true);
            $select
        $preflight
        return changed.Count;
    }

    static void Reset()
    {
        AssetDatabase.graph.Clear();
        AssetDatabase.single.Clear();
        AssetDatabase.batches.Clear();
        AssetDatabase.scans = 0;
        AssetDatabase.missingPaths = false;
        AssetDatabase.fault = null;
        AssetDatabase.graph[Scene] = new[] { A, B, C };
        AssetDatabase.graph[Folder] = new[] { A };
        foreach (string path in new[] { A, B, C }) AssetDatabase.graph[path] = new[] { path };
    }

    void Reject(string label, params string[] paths) => Reject(label, () => Admit(paths));

    static void Reject(string label, Action attempt)
    {
        try { attempt(); }
        catch (FormatException) { Check(true, label); return; }
        catch (InvalidOperationException) { Check(true, label); return; }
        throw new Exception(label + " admitted a write");
    }

    public static int Run()
    {
        var test = new AtlasCheck();
        var graph = AssetDatabase.graph;
        var targets = new[] { A, B, C };
        Reset();
        AssetDatabase.missingPaths = true;
        Check(test.Admit(Array.Empty<string>()) == 0, "Empty atlas");
        Check(test.Admit(targets, false) == 0, "Unchanged UVs");
        Check(AtlasDependencies(Scene, new HashSet<string>()).Count == 0, "Empty target set");
        Check(AssetDatabase.scans == 0 && AssetDatabase.single.Count == 0 &&
              AssetDatabase.batches.Count == 0, "Read-only atlas queried project");
        test.Reject("Missing enumeration", A);
        Reset();
        Check(test.Admit(targets) == 3, "Current scene and self permitted");
        Check(AssetDatabase.batches.Count == 0, "Empty external batch");
        Check(test.Admit(new[] { A }, false, true) == 1, "Split needs a write");
        Check(AssetDatabase.scans == 2, "One scan per write set");
        graph[Other] = new[] { A };
        test.Reject("Other scene", A);
        Reject("Split with other scene", () => test.Admit(new[] { B, A }, changedUV: false, split: true));
        graph[Other] = Array.Empty<string>();
        Check(test.Admit(new[] { A }) == 1, "Removed reference still blocked");
        graph[Prefab] = new[] { C };
        test.Reject("Prefab reference", A, B, C);
        Check(test.Admit(new[] { A, B }) == 2, "Unrelated prefab");
        graph[A] = new[] { A, B };
        graph[B] = new[] { B, A };
        Check(AtlasDependencies(Scene, new HashSet<string>(targets)).SetEquals(targets),
              "Mixed external and reciprocal target references");
        graph.Remove(Prefab);
        Check(AtlasDependencies(Scene, new HashSet<string>(targets)).SetEquals(new[] { A, B }),
              "Only cross-target references block");
        test.Reject("Cross target", A, B);
        test.Reject("Non-writing mesh references target", B);
        Check(test.Admit(new[] { C }) == 1, "Unique third mesh");
        graph[Prefab] = new[] { "Assets/Material.mat" };
        Check(ExternalDependencies(null).SetEquals(new[] { A, B, C, "Assets/Material.mat" }),
              "Cleanup includes scene and non-mesh references");
        Check(ExternalDependencies(Scene).SetEquals(new[] { A, B, "Assets/Material.mat" }),
              "Cleanup excludes only named scene and self");

        Reset();
        for (int i = 0; i < 4096; i++) graph["Assets/File" + i + ".asset"] = Array.Empty<string>();
        graph[Other] = new[] { C };
        test.Reject("Last external reference", targets);
        Check(AssetDatabase.scans == 1, "Repeated project enumeration");
        Check(AssetDatabase.batches.Count == 1, "Expected one external batch");
        Check(AssetDatabase.batches[0].Length == 4097 &&
              new HashSet<string>(AssetDatabase.batches[0]).SetEquals(graph.Keys.Except(targets).Except(new[] { Scene, Folder })),
              "External batch omitted or included wrong paths");
        Check(AssetDatabase.single.Count == 3 && new HashSet<string>(AssetDatabase.single).SetEquals(targets),
              "Expected one direct call per target");
        Console.WriteLine("4097 external sources, 3 targets, 1 enumeration, 1 batch, 3 target calls");

        Reset();
        graph[Prefab] = null;
        test.Reject("Null batch", A);
        graph[Prefab] = new string[] { null };
        test.Reject("Null dependency", A);
        graph[Prefab] = new[] { "" };
        test.Reject("Empty dependency", A);
        graph[Prefab] = Array.Empty<string>();
        AssetDatabase.fault = Prefab;
        test.Reject("Database exception in batch", A);
        AssetDatabase.fault = B;
        test.Reject("Database exception on second target", A, B);
        AssetDatabase.fault = null;
        graph[B] = null;
        test.Reject("Null target dependencies", A, B);
        graph[B] = new[] { "" };
        test.Reject("Empty target dependency", A, B);
        graph[B] = new[] { B };
        graph[""] = Array.Empty<string>();
        test.Reject("Malformed project path", A);
        Reset();
        test.Reject("Missing mesh path", A, "");
        test.Reject("Null mesh path", (string)null);
        try { test.Admit(new[] { A }, local: false); throw new Exception("Local conflict admitted"); }
        catch (InvalidOperationException) { Check(true, "Local conflict refused"); }
        return checks;
    }
}
"@
Add-Type -TypeDefinition $test
$count = [AtlasCheck]::Run()
Write-Output "$count Unity atlas ownership checks passed. Eight timing labels and preflight ordering verified."
