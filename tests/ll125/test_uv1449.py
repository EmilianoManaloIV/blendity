# SPDX-License-Identifier: GPL-2.0-or-later
"""CPU-only round 1449 check. Run with Python and PowerShell 7, without Unity."""
from pathlib import Path
import shutil
import subprocess
import unittest

EDITOR = Path(__file__).resolve().parents[2] / "bridges/unity/com.blendity.livelink/Editor"

HARNESS = r"""
using System;
using System.Collections.Generic;
using System.Linq;
namespace Blendity.LiveLink {
    // GLB_TYPE
    struct Vector3 {
        public float x, y, z;
        public Vector3(float a, float b, float c) { x = a; y = b; z = c; }
    }

    public static class NativeReplay {
        // ALIGN_METHOD

        // Corners 0 and 3 share a position and smooth normal, but have different UV0.
        static GlbMesh Incoming() => new GlbMesh {
            Positions = new float[]{0,0,0, 1,0,0, 0,1,0, 0,0,0, -1,0,0},
            Normals = new float[]{0,0,1, 1,0,0, 0,1,0, 0,0,1, -1,0,0},
            Uvs = new float[]{0,0, 1,0, 0,1, 1,1, .5f,.5f},
            VertexOf = new[]{9,3,8,9,2}, NormalGroup = new[]{0,1,2,0,4},
            Slots = {5,7}, Submeshes = {new[]{0,1,2}, new[]{3,2,4}}
        };

        static void Check(bool ok, string name) {
            if (!ok) throw new Exception(name);
        }

        public static void Run() {
            var a = new Vector3(0,0,0);
            var b = new Vector3(1,0,0);
            var c = new Vector3(0,1,0);
            var d = new Vector3(-1,0,0);
            var original = new[]{a,b,c,a,d};
            var first = new[]{0,1,2};
            var last = new[]{3,2,4};
            var m = Incoming();
            Check(AlignNativeOrder(m, original, new[]{first,last}), "exact replay");
            Check(m.Uvs.SequenceEqual(Incoming().Uvs), "exact UV0");

            // Unity order 3,4,1,0,2. Picking the first matching position swaps seam UVs.
            var native = new[]{a,d,b,a,c};
            var parts = new[]{new[]{3,2,4},new[]{0,4,1}};
            Check(AlignNativeOrder(m, native, parts), "renumbered seam");
            Check(m.Positions.SequenceEqual(new float[]{0,0,0, -1,0,0, 1,0,0, 0,0,0, 0,1,0}), "positions");
            Check(m.Normals.SequenceEqual(new float[]{0,0,1, -1,0,0, 1,0,0, 0,0,1, 0,1,0}), "normals");
            Check(m.Uvs.SequenceEqual(new float[]{1,1, .5f,.5f, 1,0, 0,0, 0,1}), "UV0");
            Check(m.VertexOf.SequenceEqual(new[]{9,2,3,9,8}), "deformation IDs");
            Check(m.NormalGroup.SequenceEqual(new[]{3,1,2,3,4}), "smooth seam representative");
            Check(m.Slots.SequenceEqual(new[]{5,7}) && m.Submeshes.Count == 2 &&
                  m.Submeshes[0].SequenceEqual(new[]{3,2,4}) &&
                  m.Submeshes[1].SequenceEqual(new[]{0,4,1}), "material corners");
            Check(AlignNativeOrder(m, native, parts), "second replay");

            void Reject(string name, Vector3[] vertices, params int[][] tris) {
                var source = Incoming();
                Check(!AlignNativeOrder(source, vertices, tris), name);
                Check(source.Uvs.SequenceEqual(Incoming().Uvs) &&
                      source.VertexOf.SequenceEqual(Incoming().VertexOf) &&
                      source.Submeshes[0].SequenceEqual(first), name + " changed fallback data");
            }
            Reject("tiny displacement", new[]{a,b,c,a,new Vector3(-1,0,1e-8f)}, first,last);
            Reject("NaN", new[]{a,b,c,a,new Vector3(-1,float.NaN,0)}, first,last);
            Reject("winding", original, first,new[]{3,4,2});
            Reject("collapsed seam", original, first,new[]{0,2,4});
            // Both seam vertices are already accounted for. A third face now
            // points the same source corner at a different coincident vertex.
            var split = Incoming();
            split.Submeshes.Add(new[]{0,1,4});
            Check(!AlignNativeOrder(split, original, new[]{first,last,new[]{3,1,4}}),
                  "split repeated corner");
            Reject("wrong partitions", original, last,first);
            Reject("missing partition", original, first);
            Reject("partial triangle", original, first,new[]{3,2});
            Reject("negative index", original, first,new[]{3,2,-1});
            Reject("past end", native, parts[0],new[]{0,4,5});
            Reject("vertex count", new[]{a,b,c,d}, first,last);
            var unused = Incoming();
            unused.Submeshes[1][0] = 0;
            Check(!AlignNativeOrder(unused, original, new[]{first,new[]{0,2,4}}), "unused vertex");
            Check(!AlignNativeOrder(new GlbMesh{Positions = new float[0]},
                  new Vector3[0], new int[0][]), "empty mesh");
        }
    }
}
"""


@unittest.skipUnless(shutil.which("pwsh"), "PowerShell 7 required for Add-Type")
class NativeReplay(unittest.TestCase):
    def test_native_chart_requires_exact_corner_bijection(self):
        reader = (EDITOR / "GlbReader.cs").read_text(encoding="utf-8")
        world = (EDITOR / "LiveLinkWorld.cs").read_text(encoding="utf-8")
        start = reader.index("public sealed class GlbMesh")
        glb = reader[start:reader.index("\n    }", start) + 6]
        start = world.index("static bool AlignNativeOrder(")
        align = world[start:world.index("\n        }", start) + 10]
        source = HARNESS.replace("// GLB_TYPE", glb).replace("// ALIGN_METHOD", align)
        subprocess.run(["pwsh", "-NoProfile", "-NonInteractive", "-Command",
                        "$ErrorActionPreference='Stop'; Add-Type -TypeDefinition ([Console]::In.ReadToEnd()); "
                        "[Blendity.LiveLink.NativeReplay]::Run()"],
                       input=source, text=True, check=True)


if __name__ == "__main__":
    unittest.main()
