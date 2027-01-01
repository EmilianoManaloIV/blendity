// SPDX-License-Identifier: GPL-2.0-or-later
// The Unity bridge's parts that need no Unity (the framing, the JSON reader, the glTF reader), run on the recorded
// Live Link session without Unity: any C# compiler, even the .NET Framework's own (C# 5):
//
//   csc /out:ReplayCheck.exe ReplayCheck.cs DiscoveryCheck.cs ..\com.blendity.livelink\Editor\LiveLinkStream.cs
//       ..\com.blendity.livelink\Editor\MiniJson.cs ..\com.blendity.livelink\Editor\GlbReader.cs
//       ..\com.blendity.livelink\Editor\LiveLinkDiscovery.cs
//   ReplayCheck.exe ..\..\..\tests\fixtures\livelink_stream.bin
//   ReplayCheck.exe --live <python> <repository's blendity folder>   (the discovery file and a reconnect: task 0275)
using System;
using System.Collections.Generic;
using System.IO;
using Blendity.LiveLink;

static class ReplayCheck
{
    static bool RejectsExtension(string line)
    {
        var stream = new LiveLinkStream();
        byte[] bytes = System.Text.Encoding.UTF8.GetBytes(line + "\n");
        stream.Feed(bytes, bytes.Length);
        try { stream.Next(); }
        catch (FormatException) { return true; }
        return false;
    }

    static bool ReflectionStream(ReceiverSession receiver)
    {
        const int count = 6 * 128 * 128;
        const string header = "{\"t\":\"ll125_lights\",\"feature\":\"lights\",\"v\":1,\"version\":1," +
            "\"peer\":\"unity-check\",\"scene\":\"s\",\"session\":\"c\",\"owner\":\"11\",\"revision\":\"7\"," +
            "\"body\":{\"type\":\"probe\",\"kind\":1,\"owner\":\"11\",\"revision\":\"7\",\"resolution\":128," +
            "\"capture\":{\"source\":\"blendity\",\"revision\":\"7\",\"format\":\"cube_rgb\",\"count\":98304," +
            "\"size\":128,\"data\":[";
        var line = new System.Text.StringBuilder(header);
        for (int i = 0; i < count; ++i)
            line.Append("0.123456,1.25,0.75,");
        line.Length--;
        string capture = line.Append("]}}}").ToString();
        byte[] bytes = System.Text.Encoding.UTF8.GetBytes(capture + "\n{\"t\":\"sync\"}\n");
        if (capture.Length <= (1 << 20) || capture.Length > (4 << 20)) return false;
        var stream = new LiveLinkStream();
        stream.Feed(bytes, 1 << 20);
        if (stream.Next() != null) return false;
        var tail = new byte[bytes.Length - (1 << 20)];
        Buffer.BlockCopy(bytes, 1 << 20, tail, 0, tail.Length);
        stream.Feed(tail, tail.Length);
        var message = receiver.Receive(stream.Next());
        if (message == null || message.Json.GetString("revision") != "7") return false;
        var data = message.Json.GetDict("body").GetDict("capture").GetList("data");
        if (data.Count != count * 3 || !data[0].Equals(0.123456) || !data[data.Count - 1].Equals(0.75))
            return false;
        if (stream.Next().Type != "sync" || stream.PendingBytes != 0) return false;
        return RejectsExtension(capture.Replace("ll125_lights", "ll125_materials")) &&
            RejectsExtension(capture.Replace("cube_rgb", "sh9_rgb")) &&
            RejectsExtension(capture.Replace("98304", "98303")) &&
            RejectsExtension(capture.Replace("0.123456", "null")) &&
            RejectsExtension(capture.Replace("\"v\":1", "\"v\":1,\"v\":1")) &&
            RejectsExtension(capture + new string(' ', (4 << 20) - capture.Length + 1));
    }

    static int Main(string[] args)
    {
        if (args.Length >= 3 && args[0] == "--live")
            return DiscoveryCheck.Run(args[1], args[2]);
        var receiver = new ReceiverSession("unity-check");
        foreach (string type in new[] { "mesh", "delete", "object" })
        {
            var frame = new LiveLinkMessage { Json = new Dictionary<string, object> {
                { "t", type }, { "id", 42d }, { "revision126", new Dictionary<string, object> {
                    { "type", "revision126" }, { "object", "42" }, { "branch", "other" } } }
            } };
            try { receiver.Receive(frame); return 1; }
            catch (FormatException) { }
            frame.Json.Remove("revision126");
            if (receiver.Receive(frame) != frame) return 1;
        }
        // Valid single raw chunk with a revision control record in its inner header.
        receiver.Scene = "s";
        receiver.Session = "c";
        receiver.Features.Add("transport", 1);
        receiver.Features.Add("lights", 1);
        if (!ReflectionStream(receiver)) return 1;
        var inner = System.Text.Encoding.UTF8.GetBytes("{\"t\":\"ll125_lights\",\"feature\":\"lights\",\"v\":1,\"peer\":\"unity-check\",\"scene\":\"s\",\"session\":\"c\",\"type\":\"revision126\"}\n");
        var chunk = new LiveLinkMessage { Bin = inner, Json = new Dictionary<string, object> {
            { "t", "ll125_chunk" }, { "peer", receiver.Peer }, { "scene", "s" }, { "session", "c" },
            { "key", "lights" }, { "rev", "1" }, { "codec", "raw" }, { "offset", 0d },
            { "total", (double)inner.Length }, { "raw", (double)inner.Length }, { "crc", 1957663238d }
        } };
        if (receiver.Receive(chunk) != null || receiver.Report != "Unsupported inner message") return 1;
        var data = File.ReadAllBytes(args.Length > 0 ? args[0] : Path.Combine("..", "..", "..", "tests", "fixtures", "livelink_stream.bin"));
        var s = new LiveLinkStream();
        s.Feed(data, data.Length);
        var counts = new SortedDictionary<string, int>();
        var meshes = new Dictionary<long, GlbMesh>();
        int n = 0, failures = 0;
        for (var m = s.Next(); m != null; m = s.Next(), n++)
        {
            int c;
            counts.TryGetValue(m.Type, out c);
            counts[m.Type] = c + 1;
            if (m.Type == "mesh")
            {
                var gm = GlbReader.ReadMesh(m.Bin);
                int tris = 0;
                foreach (var sm in gm.Submeshes)
                    tris += sm.Length / 3;
                int verts = (int)m.Json.GetNumber("verts");
                foreach (int v in gm.VertexOf)
                    if (v < 0 || v >= verts)
                        failures++;
                meshes[m.Json.GetId("id")] = gm;
                /* The normals worked out again from the positions agree with the file's (the sign of the winding). */
                var again = GlbReader.SmoothNormals(gm, gm.Positions);
                int agree = 0;
                for (int i = 0; i < gm.VertexCount; i++)
                    if (again[i * 3] * gm.Normals[i * 3] + again[i * 3 + 1] * gm.Normals[i * 3 + 1] + again[i * 3 + 2] * gm.Normals[i * 3 + 2] > 0.5f)
                        agree++;
                if (agree < gm.VertexCount * 9 / 10)
                    failures++;
                Console.WriteLine("  normals worked out again agree with the file's at {0} of {1} vertices", agree, gm.VertexCount);
                Console.WriteLine("mesh {0}: {1} vertices ({2} in the mesh), {3} triangles, {4} submeshes", m.Json.GetId("id"), gm.VertexCount, verts, tris, gm.Submeshes.Count);
            }
            if (m.Type == "lightvolume" && !m.Json.GetBool("none"))
            {
                bool source;
                if (!ReceiverSession.VolumeSettings(m.Json, out source) ||
                    source != m.Json.GetBool("bake_in_blendity")) failures++;
                var local = new Dictionary<string, object>(m.Json);
                local["bake_in_blendity"] = false;
                local["bake"] = true;
                if (!ReceiverSession.VolumeSettings(local, out source) || source) failures++;
                foreach (var key in new[] { "resolution", "color", "intensity", "bake" })
                {
                    var invalid = new Dictionary<string, object>(m.Json);
                    invalid[key] = key == "resolution" ? (object)new List<object> { 1d, 2d, 3.5 } : "bad";
                    if (ReceiverSession.VolumeSettings(invalid, out source) || source) failures++;
                }
            }
            if (m.Type == "lightvolumebake")
            {
                if (ReceiverSession.CheckVolumeBake(m.Json, m.Bin) != null) failures++;
                var bad = new Dictionary<string, object>(m.Json);
                bad["resolution"] = new List<object> { 6.5, 3d, 6d };
                if (ReceiverSession.CheckVolumeBake(bad, m.Bin) == null) failures++;
                bad["resolution"] = m.Json["resolution"];
                bad["rotation"] = new List<object> { 0d, 0d, 0d, 0d };
                if (ReceiverSession.CheckVolumeBake(bad, m.Bin) == null) failures++;
                var corrupt = (byte[])m.Bin.Clone();
                corrupt[0] ^= 1;
                if (ReceiverSession.CheckVolumeBake(m.Json, corrupt) == null) failures++;
                Buffer.BlockCopy(BitConverter.GetBytes(float.NaN), 0, corrupt, 0, 4);
                bad["rotation"] = m.Json["rotation"];
                bad["crc"] = (double)ReceiverSession.Crc32(corrupt);
                if (ReceiverSession.CheckVolumeBake(bad, corrupt) == null) failures++;
            }
            if (m.Type == "deform")
            {
                GlbMesh gm;
                if (!meshes.TryGetValue(m.Json.GetId("id"), out gm) || !GlbReader.Deform(gm, m.Bin, new float[gm.Positions.Length]))
                    failures++;
            }
        }
        foreach (var kv in counts)
            Console.Write(kv.Key + " " + kv.Value + "  ");
        Console.WriteLine();
        if (s.PendingBytes != 0)
            failures++;
        Console.WriteLine(failures == 0 ? "REPLAY OK: " + n + " messages" : "REPLAY FAILED: " + failures + " problem(s)");
        return failures == 0 && n > 20 ? 0 : 1;
    }
}
