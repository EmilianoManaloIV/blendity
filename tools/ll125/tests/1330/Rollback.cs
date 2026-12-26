// SPDX-License-Identifier: GPL-2.0-or-later
namespace Blendity.LiveLink
{
    using System.Linq;
    using Json = System.Collections.Generic.Dictionary<string, object>;

    public class LiveLinkApplier
    {
        static class Undo
        {
            public static event Action undoRedoPerformed;
            public static void Notify() => undoRedoPerformed?.Invoke();
            public static bool fail;
            public static void RevertAllDownToGroup(int group)
            {
                Notify();
                if (fail) throw new InvalidOperationException("rollback");
            }
            public static void IncrementCurrentGroup() {}
            public static int GetCurrentGroup() => 1;
            public static void SetCurrentGroupName(string name) {}
            public static void CollapseUndoOperations(int group) {}
        }

        class LiveLinkMessage
        {
            public bool VerifiedTransfer = true;
            public string Type;
            public byte[] Bin = Array.Empty<byte>();
            public Json Json;
        }
        static class EditorApplication { public static bool isPlayingOrWillChangePlaymode => false; }
        static class Lightmapping { public static bool isRunning => false; }
        record struct Vector4(int x, int y, int z, int w);
        class Native { public static implicit operator bool(Native obj) => obj != null; }
        class MeshRenderer : Native
        {
            public int lightmapIndex = -1;
            public Vector4 lightmapScaleOffset = new Vector4(1,1,0,0);
            public string[] sharedMaterials = { "imported" };
        }
        class BlendityLink : Native
        {
            public Native BakedPage { get; set; }
            public Native BakedMesh = new Native();
            public string BakedGeometry = "exact";
            public BlendityLink[] BakedDirectLights = Array.Empty<BlendityLink>();
        }
        class Owner : Native
        {
            public MeshRenderer renderer = new MeshRenderer();
            public BlendityLink link = new BlendityLink();
            public T GetComponent<T>() where T : Native => (T)(typeof(T) == typeof(MeshRenderer) ? (Native)renderer : link);
            public bool TryGetComponent<T>(out T value) where T : Native => (value = GetComponent<T>());
        }
        class Map
        {
            public Native lightmapColor { get; set; }
            public bool lightmapDir => false;
            public bool shadowMask => false;
        }
        enum LightmapsMode { NonDirectional }
        static class LightmapSettings
        {
            public static Map[] lightmaps = Array.Empty<Map>();
            public static LightmapsMode lightmapsMode => LightmapsMode.NonDirectional;
        }

        bool root = true, Playing = false;
        string Report { get; set; }
        LiveLinkApplier receiver => this;
        ulong assetRevision, atlasRevision;
        Dictionary<long,Owner> Objects = new() { [10] = new(), [11] = new() };
        Dictionary<long,Native> installed = new();
        Dictionary<long,bool> assignments = new();
        Dictionary<MeshRenderer,string[]> importedSlots = new();
        Dictionary<BlendityLink,int> lightUsers = new();
        record Chart(string Signature);
        Dictionary<long,Chart> charts = new();
        Native OwnMesh(Owner go) => go.link.BakedMesh;
        string signature = "exact";
        string GeometrySignature(Native mesh) => signature;
        bool SupportsSavedDirect(BlendityLink[] lights) => true;
        void Install(Owner go, Native page) => go.renderer.lightmapIndex = 0;

        // WATCH
        // APPLY

        void ImportAssets(long id, Json body)
        {
            var renderer = Objects[id].renderer;
            assignments[id] = true;
            importedSlots[renderer] = renderer.sharedMaterials;
        }

        // Model page commits around the actual renderer and geometry preflight.
        void ImportAtlas(Json body, byte[] bin)
        {
            long id = 10;
            var go = Objects[id];
            var renderer = go.renderer;
            var link = go.link;
            var mesh = OwnMesh(go);
            var maps = LightmapSettings.lightmaps;
            bool replace = false;
            var next = charts;
            // GUARD
            installed[id] = link.BakedPage = body.ContainsKey("clear") ? null : new Native();
        }

        bool Send(int revision, bool assets = false, bool clear = false) => ApplyBulk(new LiveLinkMessage {
            Type = assets ? "ll125_assets" : "ll125_atlas",
            Json = new Json { ["owner"] = assets ? "10" : "0", ["revision"] = revision.ToString(),
                ["version"] = 1d, ["body"] = clear ? new Json { ["clear"] = true } : new Json() }
        });

        static LiveLinkApplier Connected()
        {
            var a = new LiveLinkApplier();
            RequireBulk(a.Send(1, assets:true) && a.Send(1), "initial import");
            a.Objects[10].renderer.sharedMaterials = new[] { "local" };
            RequireBulk(a.Send(13), "page delta");
            return a;
        }

        public static string Check()
        {
            var a = Connected();
            var peer = Connected();
            var go = a.Objects[10];
            var page = go.link.BakedPage;
            var other = a.Objects[11].link.BakedPage = new Native();
            go.renderer.lightmapScaleOffset = new Vector4(2,1,0,0);
            RequireBulk(!a.Send(14) && a.Report.Contains("Keeping native") && a.atlasRevision == 13 &&
                go.link.BakedPage == page && go.renderer.lightmapScaleOffset.x == 2, "ST rejection");
            go.renderer.lightmapScaleOffset = new Vector4(1,1,0,0);
            RequireBulk(a.Send(15) && go.link.BakedPage != page, "retry: " + a.Report);
            RequireBulk(peer.Send(15), "another watcher detached");
            go.link.BakedGeometry = "edited";
            RequireBulk(!a.Send(16) && a.Report.Contains("edited mesh"), "geometry rejection");
            go.link.BakedGeometry = "exact";
            RequireBulk(a.Send(16, clear:true) && !go.link.BakedPage && a.Objects[11].link.BakedPage == other &&
                go.renderer.sharedMaterials.Single() == "local", "clear with override");

            // Without asset assignments a changed chart alone also used to detach.
            var uv = new LiveLinkApplier();
            RequireBulk(uv.Send(13), "chart import");
            uv.charts[10] = new Chart(uv.signature);
            uv.signature = "edited";
            RequireBulk(!uv.Send(14) && uv.Report.Contains("edited mesh"), "local chart edit");
            uv.signature = "exact";
            RequireBulk(uv.Send(15), "retry restored chart");

            Undo.fail = true;
            go.renderer.lightmapScaleOffset = default;
            try { a.Send(17); throw new Exception("expected failed rollback"); }
            catch (InvalidOperationException ex) when (ex.Message == "rollback") {}
            finally { Undo.fail = false; }
            Undo.Notify();
            RequireBulk(!a.Send(18) && a.Report.Contains("Reconnect after Undo"), "operator undo");
            var redo = Connected();
            redo.Objects[10].renderer.sharedMaterials = redo.importedSlots[redo.Objects[10].renderer];
            redo.Objects[10].link.BakedPage = new Native();
            Undo.Notify();
            RequireBulk(redo.bulkDetached && redo.Objects[10].renderer.lightmapIndex == 0, "operator redo");
            return "PASS rollback, retry, peer, geometry, clear, exception, Undo and Redo";
        }
    }
}
