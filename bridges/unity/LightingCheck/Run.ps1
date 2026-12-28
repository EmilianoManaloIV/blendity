# SPDX-License-Identifier: GPL-2.0-or-later
# Run in a fresh pwsh. Compile the production callbacks and trim/mode functions
# against a fake editor whose lighting manager throws during scene transitions.
$ErrorActionPreference = 'Stop'
$source = Get-Content -Raw -LiteralPath (Join-Path $PSScriptRoot '../com.blendity.livelink/Editor/LiveLinkLightmaps.cs')
function Get-LightingSection([string]$start, [string]$end) {
    $i = $source.IndexOf($start)
    $j = $source.IndexOf($end, $i)
    return $source.Substring($i, $j - $i)
}
$trim = Get-LightingSection 'static void TrimUnusedPages()' 'void ApplyPage('
$queue = Get-LightingSection 'static readonly HashSet<Scene> pendingLighting' 'static void RestorePages('
$code = @"
using System;
using System.Collections.Generic;
namespace UnityEngine {
    static class Object {
        public static T[] FindObjectsOfType<T>(bool inactive) {
            LightingCheck.Guard();
            if (!inactive) throw new Exception("Inactive users omitted");
            return LightingCheck.Users<T>.items;
        }
    }
}
public static class LightingCheck {
    public static class Users<T> { public static T[] items = Array.Empty<T>(); }
    class Renderer { public int lightmapIndex; }
    class Terrain { public int lightmapIndex; }
    class Texture2D { public static implicit operator bool(Texture2D t) => t != null; }
    class Map { public Texture2D lightmapColor, lightmapDir, shadowMask; }
    enum LightmapsMode { NonDirectional, CombinedDirectional }
    static class LightmapSettings {
        public static Map[] lightmaps { get { Guard(); return maps; } set { Guard(); maps = value; } }
        public static LightmapsMode lightmapsMode { get { Guard(); return mode; } set { Guard(); mode = value; } }
    }
    static class Lightmapping {
        public static bool isRunning { get { if (blocked) throw new Exception("Manager unavailable"); return baking; } }
        public static bool lightingDataAsset { get { Guard(); return native; } }
    }
    static bool blocked, baking, native;
    public static void Guard() { if (blocked || baking) throw new Exception("Unsafe lighting access"); }
    class InitializeOnLoadMethodAttribute : Attribute {}
    class Scene { public bool isLoaded = true; public bool IsValid() => isLoaded; }
    enum OpenSceneMode { Single, Additive }
    enum NewSceneMode { Single }
    static class EditorSceneManager {
        public static Action<Scene> sceneClosed;
        public static Action<Scene,int,NewSceneMode> newSceneCreated;
        public static Action<Scene,OpenSceneMode> sceneOpened;
        public static Action<Scene,Scene> activeSceneChangedInEditMode;
    }
    static class EditorApplication {
        public static Action delayCall;
        public static bool isPlayingOrWillChangePlaymode = false, isCompiling = false, isUpdating = false;
    }
    static class PrefabStageUtility { public static object GetCurrentPrefabStage() => null; }
    static class SceneManager {
        public static int sceneCount = 1;
        public static Scene GetSceneAt(int i) => current;
        public static Scene GetActiveScene() => current;
    }
    static Scene current = new Scene();
    static List<Scene> restored = new List<Scene>();
    static void RestorePages(Scene scene) { Guard(); restored.Add(scene); }
    static Map[] maps;
    static LightmapsMode mode;
    static readonly Dictionary<int, Texture2D> appended = new Dictionary<int, Texture2D>();
    $trim
    $queue
    static int checks;
    static void Check(bool ok, string why) { if (!ok) throw new Exception(why); ++checks; }
    static void Tick() {
        var work = EditorApplication.delayCall;
        EditorApplication.delayCall = null;
        Check(work != null && work.GetInvocationList().Length == 1, "Expected one coalesced callback");
        work();
    }
    public static int Run() {
        WatchBakedScenes();
        Tick();
        Check(restored.Count == 1, "Startup");
        restored.Clear();
        var page = new Texture2D();
        var owned = new Map { lightmapColor = page };
        maps = new[] {owned};
        appended[0] = page;
        blocked = true;
        QueueLighting(trim:true);
        EditorSceneManager.sceneClosed(current);
        TrimBeforeReplacement(current);
        current.isLoaded = false;
        Tick();
        current = new Scene();
        EditorSceneManager.newSceneCreated(current, 0, NewSceneMode.Single);
        EditorSceneManager.activeSceneChangedInEditMode(null, current);
        blocked = false;
        Tick();
        Check(appended.Count == 0 && maps.Length == 1, "NewScene inherited a stale claim");
        appended[0] = page;
        blocked = true;
        var stale = new Scene();
        EditorSceneManager.sceneOpened(stale, OpenSceneMode.Additive);
        EditorSceneManager.sceneClosed(stale);
        EditorSceneManager.sceneOpened(current, OpenSceneMode.Additive);
        EditorSceneManager.activeSceneChangedInEditMode(stale, current);
        blocked = false;
        baking = true;
        Tick();
        Check(maps.Length == 1 && restored.Count == 0, "Bake touched");
        baking = false;
        Tick();
        Check(maps.Length == 0 && restored.Count == 1 && restored[0] == current, "Additive close/reopen");
        restored.Clear();
        maps = new[] {owned};
        appended[0] = page;
        mode = LightmapsMode.CombinedDirectional;
        Users<Renderer>.items = new[] { new Renderer {lightmapIndex=0} };
        QueueLighting(trim:true, activation:true);
        Tick();
        Check(maps.Length == 1 && mode == LightmapsMode.NonDirectional, "Live owned color slot");
        Users<Renderer>.items = Array.Empty<Renderer>();
        Users<Terrain>.items = new[] { new Terrain {lightmapIndex=0} };
        QueueLighting(trim:true);
        Tick();
        Check(maps.Length == 1, "Terrain reference");
        Users<Terrain>.items = Array.Empty<Terrain>();
        mode = LightmapsMode.CombinedDirectional;
        foreach (var other in new[] { new Map {lightmapColor=page, lightmapDir=page},
            new Map {lightmapColor=page, shadowMask=page}, new Map {lightmapColor=new Texture2D()} }) {
            maps = new[] {other};
            appended[0] = page;
            QueueLighting(trim:true, activation:true);
            Tick();
            Check(maps.Length == 1 && maps[0] == other && mode == LightmapsMode.CombinedDirectional, "User slot changed");
        }
        maps = new[] {owned};
        appended[0] = page;
        native = true;
        QueueLighting(trim:true, activation:true);
        Tick();
        Check(maps.Length == 1 && mode == LightmapsMode.CombinedDirectional && appended.Count == 0, "Native bake");
        native = false;
        appended[0] = page;
        blocked = true;
        EditorSceneManager.sceneOpened(stale, OpenSceneMode.Additive);
        EditorSceneManager.sceneOpened(current, OpenSceneMode.Single);
        blocked = false;
        Tick();
        Check(restored.Count == 1 && restored[0] == current && appended.Count == 0, "Single reopen");
        native = false;
        maps = new[] {owned};
        appended[0] = page;
        QueueLighting(trim:true);
        TrimBeforeReplacement(current);
        Check(maps.Length == 0, "Old page stranded by immediate replacement");
        Tick();
        return checks;
    }
}
"@
Add-Type -TypeDefinition $code
Write-Output "$([LightingCheck]::Run()) Unity lighting lifecycle checks passed"
