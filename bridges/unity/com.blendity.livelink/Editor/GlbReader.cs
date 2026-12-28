// SPDX-License-Identifier: GPL-2.0-or-later
// The glTF 2.0 binaries Live Link sends (docs/LIVELINK.md, "mesh"), read into Unity's layout without UnityEngine:
// glTF's axes mirrored back in X (which is Unity's own left-handed Y up: Blendity's numbers come back exactly), the
// winding reversed back, V flipped back, one submesh per material slot, and for each vertex its mesh vertex (_VERT),
// which a "deform" message moves.
using System;
using System.Collections.Generic;
using System.Text;

namespace Blendity.LiveLink
{
    public sealed class GlbMesh
    {
        public float[] Positions;   // x, y, z per vertex (Unity's axes)
        public float[] Normals;     // x, y, z per vertex
        public readonly List<float> LightmapUvs = new List<float>();
        public float[] Uvs;         // u, v per vertex
        public int[] VertexOf;      // each vertex's mesh vertex (what a deform's positions are indexed by)
        public int[] NormalGroup;   // vertices that share a mesh vertex and had the same normal: one smooth normal
        public float[] Joints, Weights;  // (round 378) four per vertex, when the mesh is skinned
        public float[] InverseBinds;     // (round 378) 16 per joint, glTF's (column-major, its axes)
        public readonly List<float[]> Targets = new List<float[]>();  // (round 378) each morph target's offsets per vertex (Unity's axes)
        public readonly List<int[]> Submeshes = new List<int[]>();  // triangles, clockwise (Unity's front)
        public readonly List<int> Slots = new List<int>();          // each submesh's material slot
        public int VertexCount { get { return Positions.Length / 3; } }
    }

    public static class GlbReader
    {
        static readonly Dictionary<string, int> Count = new Dictionary<string, int> { { "SCALAR", 1 }, { "VEC2", 2 }, { "VEC3", 3 }, { "VEC4", 4 }, { "MAT4", 16 } };

        public static void Parse(byte[] glb, out Dictionary<string, object> doc, out byte[] bin)
        {
            if (glb.Length < 20 || BitConverter.ToUInt32(glb, 0) != 0x46546C67u || BitConverter.ToUInt32(glb, 4) != 2u)
                throw new FormatException("not a glTF 2.0 binary");
            doc = null;
            bin = new byte[0];
            int off = 12, length = (int)Math.Min(BitConverter.ToUInt32(glb, 8), (uint)glb.Length);
            while (off + 8 <= length)
            {
                int size = (int)BitConverter.ToUInt32(glb, off);
                uint kind = BitConverter.ToUInt32(glb, off + 4);
                off += 8;
                if (size < 0 || size > length - off)
                    throw new FormatException("Invalid GLB chunk size");
                if (kind == 0x4E4F534Au)
                    doc = MiniJson.Parse(Encoding.UTF8.GetString(glb, off, size)) as Dictionary<string, object>;
                else if (kind == 0x004E4942u)
                {
                    bin = new byte[size];
                    Buffer.BlockCopy(glb, off, bin, 0, size);
                }
                off += size;
            }
            if (doc == null)
                throw new FormatException("a glTF binary without its JSON chunk");
        }

        /// <summary>Accessor `index` as floats (float or unsigned-int components), `n` per element.</summary>
        public static float[] Floats(Dictionary<string, object> doc, byte[] bin, int index, out int n)
        {
            var a = Entry(doc, "accessors", index);
            var view = Entry(doc, "bufferViews", Integer(a, "bufferView"));
            if (!Count.TryGetValue(a.GetString("type"), out n) || a.ContainsKey("sparse"))
                throw new FormatException("Unsupported Live Link accessor");
            int count = Integer(a, "count"), type = Integer(a, "componentType");
            int width = type == 5126 || type == 5125 ? 4 : type == 5123 ? 2 : type == 5121 ? 1 : 0;
            bool normalized = a.GetBool("normalized");
            int stride = Integer(view, "byteStride", n * width);
            int start = Integer(view, "byteOffset", 0), offset = Integer(a, "byteOffset", 0);
            int length = Integer(view, "byteLength");
            if (width == 0 || (normalized && width == 4) || stride < n * width || count == 0 ||
                Integer(view, "buffer", 0) != 0 || length > bin.Length - start ||
                offset + (long)(count - 1) * stride + n * width > length)
                throw new FormatException("Invalid Live Link buffer view");

            var r = new float[count * n];
            for (int i = 0; i < count; i++)
            {
                int row = start + offset + i * stride;
                for (int c = 0; c < n; c++)
                {
                    int at = row + c * width;
                    float value = type == 5126 ? BitConverter.ToSingle(bin, at) : type == 5125 ? BitConverter.ToUInt32(bin, at)
                                : type == 5123 ? BitConverter.ToUInt16(bin, at) : bin[at];
                    if (float.IsNaN(value) || float.IsInfinity(value))
                        throw new FormatException("Non-finite mesh data");
                    r[i * n + c] = normalized ? value / (width == 1 ? 255f : 65535f) : value;
                }
            }
            return r;
        }

        static Dictionary<string, object> Entry(Dictionary<string, object> doc, string key, int index)
        {
            var list = doc.GetList(key);
            var entry = list != null && index >= 0 && index < list.Count ? list[index] as Dictionary<string, object> : null;
            if (entry == null) throw new FormatException("Invalid " + key + " reference");
            return entry;
        }

        static int Integer(Dictionary<string, object> obj, string key, int fallback = -1)
        {
            double value = obj.ContainsKey(key) ? obj.GetNumber(key, -1) : fallback;
            if (!(value >= 0 && value <= int.MaxValue && value == (int)value))
                throw new FormatException("Invalid " + key);
            return (int)value;
        }

        static float[] Channel(Dictionary<string, object> doc, byte[] bin, Dictionary<string, object> source,
                               string key, int width, int vertices = -1)
        {
            int index = Integer(source, key);
            var accessor = Entry(doc, "accessors", index);
            if ((key == "indices" || key == "JOINTS_0") &&
                (Integer(accessor, "componentType") == 5126 || accessor.GetBool("normalized")))
                throw new FormatException("Invalid integer channel " + key);
            int n;
            var values = Floats(doc, bin, index, out n);
            if (n != width || (vertices >= 0 && values.Length / n != vertices))
                throw new FormatException("Invalid shape for " + key);
            return values;
        }

        public static GlbMesh ReadMesh(byte[] glb)
        {
            Dictionary<string, object> doc;
            byte[] bin;
            Parse(glb, out doc, out bin);
            var mesh = new GlbMesh();
            var pos = new List<float>();
            var nrm = new List<float>();
            var uv = new List<float>();
            var vof = new List<int>();
            var sourceMesh = Entry(doc, "meshes", 0);
            var prims = sourceMesh.GetList("primitives");
            if (prims == null || prims.Count == 0) throw new FormatException("Missing mesh primitives");
            bool? mapped = null;
            for (int i = 0; i < prims.Count; i++)
            {
                var prim = Entry(sourceMesh, "primitives", i);
                var attributes = prim.GetDict("attributes");
                if (attributes == null) throw new FormatException("Missing mesh attributes");
                bool hasMap = attributes.ContainsKey("_VERT");
                if (mapped.HasValue && mapped.Value != hasMap) throw new FormatException("Partial vertex map");
                mapped = hasMap;
                ReadPrimitive(doc, bin, prim, mesh, pos, nrm, uv, vof);
            }
            mesh.Positions = pos.ToArray();
            mesh.Normals = nrm.ToArray();
            mesh.Uvs = uv.ToArray();
            mesh.VertexOf = vof.ToArray();
            mesh.NormalGroup = NormalGroups(mesh);
            var skins = doc.GetList("skins");
            if (mesh.Joints != null && (skins == null || skins.Count == 0))
                throw new FormatException("Missing skin binds");
            if (skins != null && skins.Count > 0)
            {
                if (mesh.Joints == null) throw new FormatException("Missing skin channels");
                var skin = Entry(doc, "skins", 0);
                var joints = skin.GetList("joints");
                mesh.InverseBinds = Channel(doc, bin, skin, "inverseBindMatrices", 16);
                int bindCount = mesh.InverseBinds.Length / 16;
                if (skin.ContainsKey("joints") && (joints == null || joints.Count != bindCount))
                    throw new FormatException("Mismatched joint and bind counts");
                foreach (float joint in mesh.Joints)
                    if (joint >= bindCount) throw new FormatException("Invalid skin joint");
            }
            return mesh;
        }

        static void ReadPrimitive(Dictionary<string, object> doc, byte[] bin, Dictionary<string, object> prim, GlbMesh mesh,
                                  List<float> pos, List<float> nrm, List<float> uv, List<int> vof)
        {
            int first = pos.Count / 3;
            if (Integer(prim, "mode", 4) != 4) throw new FormatException("Expected triangles");
            var at = prim.GetDict("attributes");
            float[] p = Channel(doc, bin, at, "POSITION", 3);
            int verts = p.Length / 3;
            float[] nm = at.ContainsKey("NORMAL") ? Channel(doc, bin, at, "NORMAL", 3, verts) : new float[verts * 3];
            float[] t = at.ContainsKey("TEXCOORD_0") ? Channel(doc, bin, at, "TEXCOORD_0", 2, verts) : null;
            // Unity stores one chart value per split vertex across all submeshes.
            bool charted = at.ContainsKey("TEXCOORD_1");
            if (first != 0 && charted != (mesh.LightmapUvs.Count != 0))
                throw new FormatException("Partial lightmap UVs");
            if (charted)
            {
                var chart = Channel(doc, bin, at, "TEXCOORD_1", 2, verts);
                for (int i = 0; i < chart.Length; i += 2)
                {
                    if (chart[i] < 0 || chart[i] > 1 || chart[i + 1] < 0 || chart[i + 1] > 1)
                        throw new FormatException("Lightmap UV outside chart");
                    mesh.LightmapUvs.Add(chart[i]);
                    mesh.LightmapUvs.Add(1f - chart[i + 1]);
                }
            }
            float[] v = at.ContainsKey("_VERT") ? Channel(doc, bin, at, "_VERT", 1, verts) : null;
            ReadSkinAndTargets(doc, bin, prim, at, mesh, verts);
            for (int i = 0; i < verts; i++)
            {
                pos.Add(-p[i * 3]); pos.Add(p[i * 3 + 1]); pos.Add(p[i * 3 + 2]);
                nrm.Add(-nm[i * 3]); nrm.Add(nm[i * 3 + 1]); nrm.Add(nm[i * 3 + 2]);
                // Missing UVs default to Unity zero, just like the synthetic UV0 in lightmapped exports.
                uv.Add(t == null ? 0f : t[i * 2]);
                uv.Add(t == null ? 0f : 1f - t[i * 2 + 1]);
                if (v != null && (v[i] < 0 || v[i] >= 2147483648f || v[i] != (int)v[i]))
                    throw new FormatException("Invalid source vertex");
                vof.Add(v != null ? (int)v[i] : first + i);
            }
            float[] idx = Channel(doc, bin, prim, "indices", 1);
            if (idx.Length % 3 != 0) throw new FormatException("Incomplete triangle");
            foreach (float index in idx)
                if (index >= verts) throw new FormatException("Triangle outside primitive");
            var tris = new int[idx.Length];
            for (int i = 0; i + 2 < idx.Length; i += 3)
            {  // (the mirror back reverses the winding back)
                tris[i] = first + (int)idx[i];
                tris[i + 1] = first + (int)idx[i + 2];
                tris[i + 2] = first + (int)idx[i + 1];
            }
            mesh.Submeshes.Add(tris);
            var extras = prim.GetDict("extras");
            mesh.Slots.Add(extras != null ? Integer(extras, "slot", mesh.Slots.Count) : mesh.Slots.Count);
        }

        /// <summary>Round 378: a primitive's joints and weights (four per vertex) and its morph targets' offsets, appended
        /// to the mesh's (its primitives in order, as the positions are).</summary>
        static void ReadSkinAndTargets(Dictionary<string, object> doc, byte[] bin, Dictionary<string, object> prim, Dictionary<string, object> at, GlbMesh mesh, int verts)
        {
            bool skin = at.ContainsKey("JOINTS_0");
            if (skin != at.ContainsKey("WEIGHTS_0") || (mesh.Submeshes.Count != 0 && skin != (mesh.Joints != null)))
                throw new FormatException("Partial skin channels");
            if (skin)
            {
                mesh.Joints = Append(mesh.Joints, Channel(doc, bin, at, "JOINTS_0", 4, verts));
                var weights = Channel(doc, bin, at, "WEIGHTS_0", 4, verts);
                foreach (float weight in weights)
                    if (weight < 0 || weight > 1) throw new FormatException("Invalid skin weight");
                // skin_weights assigns stationary vertices to a still joint with weight one.
                for (int i = 0; i < weights.Length; i += 4)
                {
                    float total = weights[i] + weights[i + 1] + weights[i + 2] + weights[i + 3];
                    if (Math.Abs(total - 1f) > 0.0001f)
                        throw new FormatException("Invalid skin weight sum");
                }
                mesh.Weights = Append(mesh.Weights, weights);
            }
            var targets = prim.GetList("targets");
            if (mesh.Submeshes.Count != 0 && (targets == null ? 0 : targets.Count) != mesh.Targets.Count)
                throw new FormatException("Partial morph targets");
            for (int t = 0; targets != null && t < targets.Count; t++)
            {
                var d = Channel(doc, bin, Entry(prim, "targets", t), "POSITION", 3, verts);
                for (int i = 0; i < verts; i++)
                    d[i * 3] = -d[i * 3];  // (glTF's axes to Unity's: X mirrored)
                if (mesh.Targets.Count <= t)
                    mesh.Targets.Add(new float[0]);
                mesh.Targets[t] = Append(mesh.Targets[t], d);
            }
        }

        static float[] Append(float[] a, float[] b)
        {
            if (a == null)
                return b;
            var r = new float[a.Length + b.Length];
            a.CopyTo(r, 0);
            b.CopyTo(r, a.Length);
            return r;
        }

        /// <summary>Each vertex's group: the first vertex with its mesh vertex and its normal (a split by UV alone stays
        /// smooth across; a split by normal, a hard edge, stays hard).</summary>
        static int[] NormalGroups(GlbMesh mesh)
        {
            var groups = new int[mesh.VertexOf.Length];
            var first = new Dictionary<string, int>();
            for (int i = 0; i < groups.Length; i++)
            {
                string key = mesh.VertexOf[i] + ":" + mesh.Normals[i * 3] + "," + mesh.Normals[i * 3 + 1] + "," + mesh.Normals[i * 3 + 2];
                int g;
                if (!first.TryGetValue(key, out g))
                {
                    g = i;
                    first[key] = i;
                }
                groups[i] = g;
            }
            return groups;
        }

        /// <summary>Normals for moved vertices: the area-weighted face normals summed over each normal group.</summary>
        public static float[] SmoothNormals(GlbMesh mesh, float[] positions)
        {
            var sum = new float[positions.Length];
            foreach (var tris in mesh.Submeshes)
                for (int t = 0; t + 2 < tris.Length; t += 3)
                    AddFaceNormal(mesh, positions, sum, tris[t], tris[t + 1], tris[t + 2]);
            var n = new float[positions.Length];
            for (int i = 0; i < mesh.NormalGroup.Length; i++)
            {
                int g = mesh.NormalGroup[i];
                float x = sum[g * 3], y = sum[g * 3 + 1], z = sum[g * 3 + 2];
                float len = (float)Math.Sqrt(x * x + y * y + z * z);
                if (len < 1e-20f)
                    continue;
                n[i * 3] = x / len;
                n[i * 3 + 1] = y / len;
                n[i * 3 + 2] = z / len;
            }
            return n;
        }

        static void AddFaceNormal(GlbMesh mesh, float[] p, float[] sum, int a, int b, int c)
        {
            float ux = p[b * 3] - p[a * 3], uy = p[b * 3 + 1] - p[a * 3 + 1], uz = p[b * 3 + 2] - p[a * 3 + 2];
            float vx = p[c * 3] - p[a * 3], vy = p[c * 3 + 1] - p[a * 3 + 1], vz = p[c * 3 + 2] - p[a * 3 + 2];
            // (Unity's convention, as its RecalculateNormals: (b - a) x (c - a) for its clockwise front faces)
            float nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
            foreach (int v in new[] { a, b, c })
            {
                int g = mesh.NormalGroup[v];
                sum[g * 3] += nx;
                sum[g * 3 + 1] += ny;
                sum[g * 3 + 2] += nz;
            }
        }

        /// <summary>A deform's positions (glTF axes, per mesh vertex) onto the mesh's vertices, in Unity's axes.</summary>
        public static bool Deform(GlbMesh mesh, byte[] positions, float[] into)
        {
            if (positions.Length % 12 != 0 || into.Length != mesh.Positions.Length) return false;
            int count = positions.Length / 12;
            for (int i = 0; i < mesh.VertexOf.Length; i++)
            {
                int v = mesh.VertexOf[i];
                if (v < 0 || v >= count)
                    return false;
                for (int c = 0; c < 3; c++)
                {
                    float value = BitConverter.ToSingle(positions, v * 12 + c * 4);
                    if (float.IsNaN(value) || float.IsInfinity(value)) return false;
                    into[i * 3 + c] = c == 0 ? -value : value;
                }
            }
            return true;
        }
    }
}
