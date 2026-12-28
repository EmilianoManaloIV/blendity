// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using Blendity.LiveLink;

public static class Mesh1092
{
    public static void Check(bool ok, string message)
    {
        if (!ok) throw new Exception(message);
    }

    // Two triangles share source vertices but have separate chart islands.
    public static byte[] Fixture(string fault = "", bool skin = true)
    {
        var views = new List<string>();
        var accessors = new List<string>();
        using (var bin = new MemoryStream())
        using (var writer = new BinaryWriter(bin))
        {
            Func<string, int, int, string> add = (type, component, count) =>
            {
                int index = views.Count;
                int width = component == 5126 ? 4 : 2;
                int size = count * width * (type == "SCALAR" ? 1 : type == "MAT4" ? 16 : type[3] - '0');
                while (bin.Length % 4 != 0) writer.Write((byte)0);
                views.Add($"{{'buffer':0,'byteOffset':{bin.Length},'byteLength':{size}}}");
                accessors.Add($"{{'bufferView':{index},'componentType':{component},'count':{count},'type':'{type}'}}");
                return index.ToString();
            };
            var primitives = new List<string>();
            for (int i = 0; i < 2; i++)
            {
                string attributes = "'POSITION':" + add("VEC3", 5126, 3);
                foreach (float f in new float[] { 0,0,0, 1,i,0, 1-i,1,0 }) writer.Write(f);
                if (i == 0 || fault != "map") attributes += ",'_VERT':" + add("SCALAR", 5126, 3);
                writer.Write(0f); writer.Write(fault == "fraction" ? 1.5f : 1f+i); writer.Write(2f+i);
                if (fault == "null") attributes += ",'TEXCOORD_1':null";
                else if (fault != "legacy" && !(fault == "partial" && i == 1))
                {
                    attributes += ",'TEXCOORD_1':" + add(fault == "shape" ? "SCALAR" : "VEC2", 5126, fault == "shape" ? 6 : 3);
                    writer.Write(fault == "nan" ? float.NaN : .125f + i * .5f);
                    writer.Write(.875f);
                    writer.Write(.375f + i * .5f); writer.Write(.875f);
                    writer.Write(.125f + i * .5f); writer.Write(.625f);
                }
                string targets = "";
                if (skin && fault != "channels")
                {
                    attributes += ",'JOINTS_0':" + add("VEC4", 5123, 3);
                    writer.Write(new byte[24]);
                    if (!(fault == "weights" && i == 1))
                    {
                        attributes += ",'WEIGHTS_0':" + add("VEC4", 5126, 3);
                        for (int v = 0; v < 3; v++)
                        {
                            writer.Write(fault == "negative" ? -1f : fault == "unweighted" ? 0f : 1f);
                            writer.Write(fault == "sum" ? 1f : 0f);
                            writer.Write(new byte[8]);
                        }
                    }
                    targets = ",'targets':[{'POSITION':" + add("VEC3", 5126, 3) + "}]";
                    writer.Write(.5f); writer.Write(new byte[32]);
                }
                string indices = add("SCALAR", 5123, 3);
                writer.Write((ushort)0); writer.Write((ushort)1); writer.Write((ushort)(fault == "index" ? 3 : 2));
                primitives.Add("{'attributes':{" + attributes + "},'indices':" + indices + targets + ",'extras':{'slot':" + (fault == "slot" ? -1 : i) + "}}");
            }
            string skins = "";
            if (skin && fault != "binds")
            {
                skins = ",'skins':[{'inverseBindMatrices':" + add("MAT4", 5126, 1) + ",'joints':[0]}]";
                if (fault == "jointCount") skins = skins.Replace("[0]", "[0,1]");
                for (int i = 0; i < 16; i++) writer.Write(i % 5 == 0 ? 1f : 0f);
            }
            while (bin.Length % 4 != 0) writer.Write((byte)0);
            string doc = "{'asset':{'version':'2.0'},'buffers':[{'byteLength':" + bin.Length +
                "}],'bufferViews':[" + string.Join(",", views) + "],'accessors':[" + string.Join(",", accessors) +
                "],'meshes':[{'primitives':[" + string.Join(",", primitives) + "]}]" + skins + "}";
            var json = Encoding.UTF8.GetBytes(doc.Replace('\'', '"').PadRight((doc.Length + 3) & ~3));
            using (var output = new MemoryStream())
            using (var glb = new BinaryWriter(output))
            {
                glb.Write(0x46546C67); glb.Write(2); glb.Write(28 + json.Length + (int)bin.Length);
                glb.Write(json.Length); glb.Write(0x4E4F534A); glb.Write(json);
                glb.Write((int)bin.Length); glb.Write(0x004E4942); glb.Write(bin.ToArray());
                return output.ToArray();
            }
        }
    }

    public static void Run()
    {
        const string interleaved = "{'bufferViews':[{'byteLength':8,'byteStride':4}]," +
            "'accessors':[{'bufferView':0,'byteOffset':1,'componentType':5121,'normalized':true,'count':2,'type':'VEC2'}]}";
        var doc = (Dictionary<string, object>)MiniJson.Parse(interleaved.Replace('\'', '"'));
        int width;
        var uv = GlbReader.Floats(doc, new byte[] {9,0,255,9,9,255,0,9}, 0, out width);
        Check(width == 2 && uv.SequenceEqual(new float[] {0,1,1,0}), "normalized strided accessor");
        byte[] bytes = Fixture();
        var a = GlbReader.ReadMesh(bytes);
        Check(a.Slots.SequenceEqual(new[] {0,1}) && a.Submeshes[0].SequenceEqual(new[] {0,2,1}) &&
            a.Submeshes[1].SequenceEqual(new[] {3,5,4}) && a.Positions[3] == -1, "mirror and slots");
        Check(a.LightmapUvs.SequenceEqual(new float[] {.125f,.125f,.375f,.125f,.125f,.375f,
            .625f,.125f,.875f,.125f,.625f,.375f}), "chart islands");
        Check(a.Weights.Length == 24 && a.Weights[12] == 1 && a.Joints.Length == 24 &&
            a.InverseBinds.Length == 16 && a.Targets[0][9] == -.5f, "skin and morph");
        var moved = new float[18];
        var positions = new byte[48];
        BitConverter.GetBytes(7f).CopyTo(positions, 0);
        Check(GlbReader.Deform(a, positions, moved) && moved[0] == -7 && moved[9] == -7, "split deform");
        BitConverter.GetBytes(float.NaN).CopyTo(positions, 0);
        Check(!GlbReader.Deform(a, positions, moved), "invalid deform");
        foreach (string fault in new[] {"slot","unweighted","channels","sum","jointCount","map","fraction","negative","binds","null","shape","partial","nan","weights","index"})
        {
            try { GlbReader.ReadMesh(Fixture(fault)); }
            catch (FormatException) { continue; }
            throw new Exception("Accepted " + fault);
        }
        Check(GlbReader.ReadMesh(Fixture("legacy", false)).LightmapUvs.Count == 0, "legacy");
        var b = GlbReader.ReadMesh(bytes);
        Check(b.LightmapUvs.SequenceEqual(a.LightmapUvs), "replay");
        b.LightmapUvs.Clear();
        Check(a.LightmapUvs.Count == 12, "instance isolation");
    }
}
