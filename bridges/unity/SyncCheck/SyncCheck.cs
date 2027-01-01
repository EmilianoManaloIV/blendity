// SPDX-License-Identifier: GPL-2.0-or-later
// Compile with Editor/{LiveLinkStream,MiniJson,LiveLinkDiscovery,SyncScope}.cs using C# 5.
// Exercises framed sender-contract examples without launching Unity.
using System;
using System.Text;
using Blendity.LiveLink;
using Json = System.Collections.Generic.Dictionary<string, object>;

static class SyncCheck
{
    const string Peer = "'peer':'unity-a','session':'c1'";
    const string Scope = "'project':'p','branch':'b','scene':'s'";
    const string Session = "{'t':'ll125','v':1,'ready':true,'scene':'s'," + Peer + "}";
    const string Pair = "{'t':'sync126'," + Scope + "," + Peer + ",'mode':'protect'}";
    const string Inventory = "{'t':'inventory126'," + Scope + "," + Peer +
        ",'mode':'protect','revision':'123','objects':['17','42']}";
    const string Revision = "'revision126':{'type':'revision126'," + Scope +
        ",'object':'17','revision':'42',";
    const string Mesh = "{'t':'mesh','id':17,'verts':3,'topology':1," + Peer + "," + Revision +
        "'component':'mesh','asset':'','op':'preview'}}";
    const string Texture = "{'t':'texture','key':5,'format':'png','non_color':false," + Peer + "," +
        Revision + "'component':'map_3_mat_Base_Map','asset':'material_mat','op':'final'}}";
    const string Delete = "{'t':'delete','id':17,'mode':'protect'," + Peer + "," + Revision +
        "'component':'root','asset':'','op':'delete'}}";

    static int checks, failures;
    static void Check(bool ok, string name)
    {
        ++checks;
        if (ok) return;
        Console.Error.WriteLine("FAILED " + name);
        ++failures;
    }

    static void Reject(Action action, string name)
    {
        try { action(); }
        catch (FormatException) { Check(true, name); return; }
        Check(false, name);
    }

    static LiveLinkMessage Wire(string header)
    {
        var stream = new LiveLinkStream();
        var bytes = Encoding.UTF8.GetBytes(header.Replace('\'', '"') + "\n");
        stream.Feed(bytes, bytes.Length);
        return stream.Next();
    }

    static void Pairing(ReceiverSession receiver, SyncScope scope)
    {
        foreach (string bad in new[] { "", "p/b", "p/b/", "p//s", "p/b/s/", "p/b/s.", "p/b/" + new string('a', 129) })
            Reject(() => new SyncScope(bad, receiver), "bad local pairing " + bad);
        Reject(() => scope.Bind(Wire(Pair).Json), "no session");
        Reject(() => receiver.Receive(Wire(Mesh)), "unsolicited revision");
        var legacy = Wire("{'t':'mesh','id':17}");
        Check(receiver.Receive(legacy) == legacy, "legacy delivery");
        receiver.Receive(Wire(Session));
        Check(receiver.Bound && !scope.Ready, "session alone cannot pair");
        Reject(() => scope.Envelope(Wire(Mesh).Json), "missing sync126");
        foreach (var bad in new[] { Pair.Replace("'b'", "'B'"), Pair.Replace("'p'", "'P'"),
            Pair.Replace("'s'", "'S'"), Pair.Replace("protect", "purge"),
            Pair.Replace("unity-a", "unity-b"), Pair.Replace("c1", "old") })
            Reject(() => scope.Bind(Wire(bad).Json), "bad sync " + bad);
        foreach (var mode in new[] { "protect", "two_way", "automatic" })
        {
            var other = new SyncScope("p/b/s", receiver);
            other.Bind(Wire(Pair.Replace("protect", mode)).Json);
            Check(other.Ready && other.Mode == mode, "supported mode " + mode);
        }
        scope.Bind(Wire(Pair).Json);
        Reject(() => scope.Bind(Wire(Pair).Json), "second sync126");
    }

    static void Membership(SyncScope scope)
    {
        Check(scope.Inventory(Wire(Inventory).Json).SetEquals(new long[] { 17, 42 }), "complete inventory");
        Check(scope.Inventory(Wire(Inventory.Replace("'17','42'", "")).Json).Count == 0, "empty inventory");
        foreach (var bad in new[] { "['17','17']", "[17]", "[null]", "['017']", "['9007199254740992']", "{}" })
            Reject(() => scope.Inventory(Wire(Inventory.Replace("['17','42']", bad)).Json), "bad membership " + bad);
        foreach (var bad in new[] { Inventory.Replace("protect", "automatic"), Inventory.Replace("unity-a", "unity-b"),
            Inventory.Replace("c1", "old"), Inventory.Replace("'b'", "'B'"), Inventory.Replace("objects", "missing") })
            Reject(() => scope.Inventory(Wire(bad).Json), "foreign or incomplete inventory " + bad);
    }

    static void Delivery(SyncScope scope)
    {
        Check(scope.Envelope(Wire(Delete).Json).GetString("op") == "delete", "root delete");
        var restore = Delete.Replace("'t':'delete'", "'t':'restore126'").Replace("'op':'delete'", "'op':'restore'");
        Check(scope.Envelope(Wire(restore).Json).GetString("op") == "restore", "root restore");
        foreach (var bad in new[] { Delete.Replace("root", "mesh"), Delete.Replace("protect", "automatic"),
            Delete.Replace("'asset':''", "'asset':'x'"), Delete.Replace("'op':'delete'", "'op':'restore'"),
            Delete.Replace("'id':17", "'id':18"), Delete.Replace("'id':17", "'id':17.00000000000000001"),
            Delete.Replace("'id':17", "'id':17,'bin':0"), Mesh.Replace("unity-a", "unity-b"),
            Mesh.Replace("c1", "old"), Mesh.Replace("'b'", "'B'"), Mesh.Replace("'17'", "'017'"),
            Mesh.Replace("'42'", "42"), Mesh.Replace("'42'", "'42\\u0000'"), Mesh.Replace("'42'", "'042'"),
            Mesh.Replace("'42'", "'0'"), Mesh.Replace("'42'", "'18446744073709551616'"),
            Mesh.Replace("'42'", "'42','revision':'43'"), Mesh.Replace("preview", "ack"),
            Mesh.Replace("'asset':'',", ""), Texture.Replace("map_3_mat_Base_Map", "mesh"),
            Texture.Replace("map_3_mat_Base_Map", "map_3_mat_Base Map"), Texture.Replace("final", "delete"),
            Texture.Replace("'asset':'material_mat'", "'asset':null") })
            Reject(() => scope.Envelope(Wire(bad).Json), "invalid delivery " + bad);
    }

    static void Ordering(SyncScope scope)
    {
        var preview = scope.Envelope(Wire(Mesh).Json);
        var final = scope.Envelope(Wire(Mesh.Replace("preview", "final")).Json);
        var cancel = scope.Envelope(Wire(Mesh.Replace("preview", "cancel")).Json);
        var texture = scope.Envelope(Wire(Texture).Json);
        Check(SyncScope.Advances("", preview), "first preview");
        Check(SyncScope.Advances("41/final/mesh", preview), "new preview");
        Check(!SyncScope.Advances("42/preview/mesh", preview), "duplicate preview");
        Check(SyncScope.Advances("42/preview/mesh", final), "same revision exact replacement");
        Check(SyncScope.Advances("42/preview/mesh", cancel), "same revision cancel");
        Check(!SyncScope.Advances("42/preview/mesh", texture), "different component cannot settle preview");
        Check(!SyncScope.Advances("42/final/mesh", cancel), "late cancel");
        Check(!SyncScope.Advances("42/cancel/mesh", final), "late final");
        Check(!SyncScope.Advances("43/final/mesh", preview), "stale preview");
        var last = scope.Envelope(Wire(Mesh.Replace("'42'", "'18446744073709551615'")).Json);
        Check(SyncScope.Advances("18446744073709551614/final/mesh", last), "uint64 ordering");
    }

    static int Main()
    {
        string token = new string('a', 32);
        string pairing = token + "/" + token + "/" + token;
        var client = new ReceiverSession("unity-" + token);
        client.Features["materials"] = 1;
        var bytes = new SyncScope(pairing, client).Hello(LiveLinkDiscovery.Hello("Unity 6000.6.7f1"), "builtin");
        string hello = Encoding.UTF8.GetString(bytes);
        Json offer = (Json)MiniJson.Parse(hello);
        Check(bytes.Length <= 512 && offer.GetString("pair126") == pairing, "paired hello size and scope");
        Check(offer.GetBool("png126") && offer.GetDict("ac") != null, "PNG and legacy colliders");
        string features = offer.GetString("ll125");
        foreach (string lane in new[] { "geometry126", "texture126", "alpha126", "recovery126", "auto127", "enforce127", "managed127", "references127", "history127" })
            Check(features.Contains(lane + "=1"), "paired feature " + lane);
        Check(!features.Contains("materials="), "exclude unscoped material extensions");
        if (Environment.GetCommandLineArgs().Length == 2 && Environment.GetCommandLineArgs()[1] == "--hello")
        {
            Console.Write(hello);
            return failures;
        }
        var receiver = new ReceiverSession("unity-a");
        var scope = new SyncScope("p/b/s", receiver);
        Pairing(receiver, scope);
        Membership(scope);
        Delivery(scope);
        Ordering(scope);
        receiver.Clear();
        Reject(() => scope.Envelope(Wire(Mesh).Json), "disconnected");
        Console.WriteLine("SyncCheck: {0} checks, {1} failures", checks, failures);
        return failures == 0 ? 0 : 1;
    }
}
