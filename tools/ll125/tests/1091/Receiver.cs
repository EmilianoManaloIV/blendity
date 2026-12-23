// SPDX-License-Identifier: GPL-2.0-or-later
// Compile alongside Editor/{MiniJson,LiveLinkStream,LiveLinkDiscovery}.cs without Unity.
using System;
using System.Text;
using Blendity.LiveLink;

static class Receiver
{
    static void Check(bool pass, string name)
    {
        if (!pass) throw new Exception(name);
        Console.WriteLine("PASS " + name);
    }

    static LiveLinkMessage Parse(string json)
    {
        var stream = new LiveLinkStream();
        var data = Encoding.UTF8.GetBytes(json.Replace('\'', '"') + "\n");
        stream.Feed(data, data.Length);
        return stream.Next();
    }

    static uint Checksum(byte[] bytes)
    {
        uint crc = uint.MaxValue;
        foreach (byte b in bytes)
        {
            crc ^= b;
            for (int i = 0; i < 8; ++i)
                crc = (crc >> 1) ^ ((crc & 1) == 0 ? 0u : 0xedb88320u);
        }
        return ~crc;
    }

    static void Main()
    {
        var r = new ReceiverSession();
        r.Features.Add("materials", 1);
        var hello = r.Hello(LiveLinkDiscovery.Hello("Unity 2022.3"), "urp");
        var offer = Parse(Encoding.UTF8.GetString(hello)).Json;
        Check(hello.Length <= 512 && offer.GetString("ll125").Contains("unity_urp=1")
            && offer.GetNumber("vg") == 1 && offer.GetDict("ac") != null
            && offer.GetString("bridge") == "1.2.5", "bounded backward compatible offer");
        Check(r.Receive(Parse("{'t':'sync'}")).Type == "sync", "legacy before announcement");
        string binding = ",'peer':'" + r.Peer + "','scene':'room','session':'s1'";
        string helloLine = "{'t':'ll125','v':1,'ready':true" + binding + "}";
        string inner = "{'t':'ll125_material','feature':'materials','v':1" + binding + "}";
        Check(r.Receive(Parse(inner)) == null, "unbound");
        r.Receive(Parse(helloLine));
        Check(r.Bound && r.Receive(Parse(inner)) != null, "ready");
        Check(r.Receive(Parse(inner.Replace("s1","s2"))) == null, "stale");
        Check(r.Receive(Parse(inner.Replace(":1",":2"))) == null, "wrong version");
        Check(r.Receive(Parse(inner.Replace("materials","transport"))) == null, "transport cannot authorize material");
        r.Features.Add("edits", 1);
        Check(r.Receive(Parse(inner.Replace("materials","edits"))) == null, "wrong module");
        Check(r.Receive(Parse(inner.Replace("materials","edits").Replace("_material","_ack"))) != null, "ack routing");
        Check(r.Receive(Parse(inner.Replace("}", ",'version':2}"))) == null, "conflicting version alias");
        var reconnect = new ReceiverSession(r.Peer);
        Check(reconnect.Peer == r.Peer && !reconnect.Bound, "stable peer without inherited session");
        var probe = Parse("{'t':'ll125_lights','body':{'type':'probe','mask':-1}}");
        Check(probe.Json.GetDict("body").GetNumber("mask") == -1, "signed reflection mask");
        foreach (string invalid in new[] {
            "{'t':'ll125_lights','body':{'mask':-1.5}}",
            "{'t':'ll125_materials','key':1,'key':2}",
            "{'t':'colliderSet','mask':-1}" })
        {
            try { Parse(invalid); throw new Exception("unexpected acceptance " + invalid); }
            catch (FormatException) { Console.WriteLine("PASS rejected " + invalid); }
        }
        var data = Encoding.UTF8.GetBytes(inner.Replace('\'', '"') + "\naaa");
        var first = Parse("{'t':'ll125_chunk','key':'room/a','rev':'1','offset':0,'codec':'raw','total':"
            + data.Length + ",'raw':" + (data.Length - 3) + ",'crc':" + Checksum(data) + binding + "}");
        first.Bin = new byte[data.Length - 3];
        Array.Copy(data, first.Bin, first.Bin.Length);
        var last = Parse("{'t':'ll125_chunk','key':'room/a','rev':'1','codec':'rle','offset':"
            + first.Bin.Length + ",'total':" + data.Length + ",'raw':3,'crc':" + Checksum(data) + binding + "}");
        last.Bin = new byte[] { 3, 97 };
        var bad = Parse("{'t':'ll125_chunk','key':'bad','rev':'1','codec':'rle','offset':0,"
            + "'total':67108864,'raw':1,'crc':1" + binding + "}");
        bad.Bin = new byte[] { 0, 1 };
        Check(r.Receive(bad) == null && r.Report.Contains("Invalid run"), "reject before reserving queue");
        Check(r.Receive(last) == null && r.Receive(first) == null, "gap and partial");
        Check(Encoding.UTF8.GetString(r.Receive(last).Bin) == "aaa", "complete raw and RLE");
        last.Bin[1]++;
        r.Receive(first);
        Check(r.Receive(last) == null && r.Report.Contains("checksum"), "bad checksum");
        r.Receive(first);
        r.Clear();
        r.Receive(Parse(helloLine.Replace("s1","s2")));
        last.Json["session"] = "s2";
        Check(r.Receive(last) == null && r.Report.Contains("Inconsistent"), "discard interrupted staging");
        Check(r.Receive(Parse(inner.Replace("s1","s2"))) != null, "fresh binding recovery");
        r.Receive(Parse(helloLine.Replace("true","false")));
        Check(!r.Bound, "busy clears binding");
        try { Parse("{'t':'ll125_chunk','bin':131073}"); throw new Exception("accepted oversize"); }
        catch (FormatException) { Console.WriteLine("PASS oversize rejected before binary"); }
    }
}
