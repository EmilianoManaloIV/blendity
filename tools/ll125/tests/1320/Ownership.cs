// SPDX-License-Identifier: GPL-2.0-or-later
namespace Blendity.LiveLink
{
    using System.IO;
    using System.Security.Cryptography;

    public class Ownership
    {
        class Mesh
        {
            public int vertexCount => 3;
            public int subMeshCount => 1;
            public (float x, float y, float z)[] vertices = { (0,0,0), (1,0,0), (0,1,0) };
            public (float x, float y)[] uv2 = { (0,.1f), (1,0), (0,1) };
            public int[] GetTriangles(int i) => new[] { 0,1,2 };
        }

        class BlendityLink
        {
#if PAIRED
            public long Id;
            public string ProjectScope;
            public BlendityLink transform => this;
            public bool IsChildOf(BlendityLink parent) => true;
#endif
            public bool BakedPage = true;
            public T GetComponent<T>() where T : class => this as T;
            public static implicit operator bool(BlendityLink link) => link != null;
        }

        readonly Dictionary<long, BlendityLink> Objects = new() { [10] = new(), [11] = new() };
        readonly Dictionary<string, bool> pages = new() { ["legacy"] = true };
        readonly Dictionary<long, (string page, string token)> bindings = new();
        readonly Dictionary<long, bool> installed = new();
        Dictionary<long, string> charts = new();
        void ClearPage(BlendityLink go) => go.BakedPage = false;

#if PAIRED
        readonly BlendityLink root = new();
        readonly object scope = new();
        readonly string journal = "paired";
        // OWNER CHECKS
#endif
        // BIND
        // SIGNATURE

        void Commit(long[] touched, Dictionary<long, string> next)
        {
            // COMMIT
        }

        void Bind(long owner, string token)
        {
            BindPage(new() { ["id"] = (double)owner, ["page"] = token == "" ? "" : "legacy", ["binding"] = token });
        }

        static void Require(bool ok, string name)
        {
            if (!ok) throw new Exception(name);
            Console.WriteLine("PASS " + name);
        }

        public static void Check() => new Ownership().Run();

        void Run()
        {
            var mesh = new Mesh();
#if PAIRED
            foreach (var pair in Objects)
            {
                pair.Value.Id = pair.Key;
                pair.Value.ProjectScope = journal;
            }
#endif
            Bind(10, "early");
            Bind(11, "other");
#if PAIRED
            try { BindPage(new() { ["id"] = 10.5 }); throw new Exception("fractional owner accepted"); }
            catch (FormatException) {}
            Objects[10].ProjectScope = "foreign";
            try { Bind(10, ""); throw new Exception("foreign owner accepted"); }
            catch (InvalidOperationException) {}
            Objects[10].ProjectScope = journal;
            Require(ExpectsPage(10, "legacy", "early"), "invalid owners preserve pending token");
            Require(Objects[10].BakedPage, "replacement waits for a validated mesh");
#else
            Require(ExpectsPage(10, "legacy", "early") && !Objects[10].BakedPage, "legacy first");
            Objects[10].BakedPage = true;
#endif
            Commit(new long[] {10}, new() { [10] = GeometrySignature(mesh) });
            Require(!ExpectsPage(10, "legacy", "early"), "pending worker superseded");
            Require(ExpectsPage(11, "legacy", "other"), "unrelated owner");
            Bind(10, "delta");
            float v = mesh.uv2[0].y;
            float rounded = 1f - (1f - v);
            Require(rounded != v, "lossy GLB fixture");
            if (ExpectsPage(10, "legacy", "delta")) mesh.uv2[0].y = rounded;
            Require(Objects[10].BakedPage && GeometrySignature(mesh) == charts[10], "page-only delta");
            Bind(10, "");
            Require(Objects[10].BakedPage, "legacy clear before atlas clear");
            mesh.uv2[0].y = MathF.BitIncrement(v);
            Bind(10, "retry");
            Require(!ExpectsPage(10, "legacy", "retry") && GeometrySignature(mesh) != charts[10],
                "one-bit local edit still detected");
            Commit(new long[] {10}, new());
            Require(!ExpectsPage(10, "legacy", "retry"), "no stale worker after clear");
            Bind(10, "fresh");
            Require(ExpectsPage(10, "legacy", "fresh"), "legacy resumes after clear");
            Bind(10, "");
            Require(!Objects[10].BakedPage && !ExpectsPage(10, "legacy", "fresh"), "explicit legacy clear");
        }
    }
}
