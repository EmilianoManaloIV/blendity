// SPDX-License-Identifier: GPL-2.0-or-later
// CPU-only. The fake clock and save callback exercise the handshake, not Unity rendering.
using System;
using System.IO;
using System.Text.Json;
using Blendity.LiveLink;

class MansionTransactionTests
{
    readonly string root = Directory.CreateDirectory(Guid.NewGuid().ToString("N")).FullName;
    readonly MansionTransaction tx;
    string Folder => tx.DirectoryName;
    string Read(string phase) => File.ReadAllText(Path.Combine(Folder, phase + ".json"));
    bool Has(string phase) => File.Exists(Path.Combine(Folder, phase + ".json"));
    void Write(string phase, string value) => File.WriteAllText(Path.Combine(Folder, phase + ".json"), value);
    static void Assert(bool ok, string detail)
    {
        if (!ok) throw new Exception(detail);
    }

    int tick, freezes, releases, saves;
    long applied = 9007199254740993L; // adjacent boundaries must survive double precision limits
    double now;
    string state = new string('c', 64);
    bool settled = true;
    Action onSave = () => {};
    int tickOffset, timeOffset;
    int Micros => tick == 0 ? 0 : 1100000;
    string Id => new string(tick == 0 ? 'a' : 'b', 32);
    string Common => JsonSerializer.Serialize(new {
        version = 1, capture_id = Id, scene = "mansion", revision = "scene-" + tick,
        session = "wire1", sequence = applied, camera = "12", tick, rate_num = 60,
        rate_den = 1, time_us = Micros, eye = "Mono", policy = "center1-ev0-v1"
    });
    const string HashA = "ca978112ca1bbdcafac231b39a23dc4da786eff8147c4e72b9807785afee48bb";
    const string HashB = "3e23e8160039594a33894f6564e1b1348bbd7a0088d42c4acb73eeaed59c009d";
    string Receipt(bool sender) => Common[..^1] + "," + JsonSerializer.Serialize(new {
        state_before = state, state_after = state, linear_sha256 = HashA, display_sha256 = HashB,
        evaluated_tick = tick, shader_time_us = Micros, samples = 1,
        algorithm = sender ? "path-center" : "urp-center", seed = sender ? (int?)1 : null,
        exposure_ev = 0, view = "Standard-sRGB"
    })[1..];

    MansionTransactionTests()
    {
        Directory.CreateDirectory(Path.Combine(root, "0"));
        Directory.CreateDirectory(Path.Combine(root, "66"));
        tx = new MansionTransaction(root, "wire1", () => now, () => releases++);
    }

    bool Step() => tx.Advance(applied, t => settled && t == tick, t => {
        Assert(t == tick && tx.Frozen, "wrong freeze");
        freezes++;
    }, () => state, (dir, id) => {
        Assert(tx.Frozen && dir == Folder && id == Id && !Has("ack"), "unguarded save");
        saves++;
        File.WriteAllText(Path.Combine(dir, "receiver.linear.rgb"), "a");
        File.WriteAllText(Path.Combine(dir, "receiver.png"), "b");
        onSave();
        return (tick + tickOffset, Micros + timeOffset);
    });

    void Ready()
    {
        Write("prepare", Common);
        applied--;
        Assert(!Step() && !tx.Frozen && !Has("ready"), "ready before applied");
        applied++;
        settled = false;
        Assert(!Step() && !tx.Frozen && !Has("ready"), "ready before settled");
        settled = true;
        Assert(!Step() && tx.Frozen && Read("ready") == Common, "missing ready");
        Assert(!Step() && !Has("receiver") && !Has("ack"), "saved before capture");
    }

    void Saved()
    {
        Ready();
        Write("capture", Common);
        Assert(!Step() && tx.Frozen && Read("receiver") == Receipt(false), "wrong evidence");
        File.WriteAllText(Path.Combine(Folder, "reference.exr"), "a");
        File.WriteAllText(Path.Combine(Folder, "reference.png"), "b");
        Write("sender", Receipt(true));
        Assert(!Step() && !Has("ack") && tx.Frozen && saves == freezes, "early ack or duplicate save");
        Write("complete", Common);
    }

    void Finish()
    {
        Saved();
        string ack = Path.Combine(Folder, "ack.json");
        Assert(Step() == (tick == 66) && !tx.Frozen && releases == freezes &&
               File.ReadAllText(ack) == Common, "wrong ack or release");
        if (tick == 66) return;
        tick = 66;
        applied++;
    }

    void ExpectAbort(string reason)
    {
        string ack = Has("ack") ? Read("ack") : null;
        try { Step(); }
        catch (Exception ex) when (ex is InvalidDataException or IOException or ArgumentException or FormatException or OverflowException)
        {
            Assert(File.Exists(Path.Combine(Folder, "receiver.abort")), "no abort for " + reason);
            tx.Abort();
            Assert(!tx.Frozen && releases == freezes && (Has("ack") ? Read("ack") : null) == ack,
                   "leak or ack for " + reason);
            return;
        }
        throw new Exception("accepted " + reason);
    }

    public static void Main()
    {
        var run = new MansionTransactionTests();
        Assert(!run.Step() && run.freezes == 0, "freeze without prepare");
        run.Finish();
        run.Finish();
        Assert(run.releases == 2 && run.saves == 2, "wrong counts");
        run.tx.Abort();
        Assert(!File.Exists(Path.Combine(run.Folder, "receiver.abort")), "aborted finished run");

        foreach (string malformed in new[] {
            "", "\uFEFF" + run.Common, run.Common + "{}", new string(' ', 16385) + run.Common,
            run.Common.Replace("{", "{\"version\":1,"), run.Common.Replace("{", "{\"path\":\"x\","),
            run.Common.Replace(":60,", ":60.0,"), run.Common.Replace(":60,", ":true,"),
            run.Common.Replace("wire1", "wire2"), run.Common.Replace("Mono", "Left"),
            run.Common.Replace("1100000", "1100001"), run.Common.Replace("\"12\"", "\"13\""),
            run.Common.Replace(run.Id, new string('B', 32)), run.Common.Replace("scene-66", "scene-0"),
            run.Common.Replace(run.Id, new string('a', 32)),
            run.Common.Replace(run.applied.ToString(), (run.applied - 1).ToString())
        })
        {
            var f = new MansionTransactionTests();
            f.Finish();
            f.Write("prepare", malformed);
            f.ExpectAbort("invalid second prepare " + malformed[..Math.Min(300, malformed.Length)]);
        }

        foreach (string phase in new[] { "capture", "ready", "sender", "receiver", "ack", "complete" })
        {
            var f = new MansionTransactionTests();
            f.Write(phase, "stale");
            f.ExpectAbort("premature " + phase);
            Assert(f.Read(phase) == "stale", "overwrote stale file");
        }

        foreach (Action<MansionTransactionTests> change in new Action<MansionTransactionTests>[] {
            f => f.state = new string('d', 64), f => f.applied++, f => f.now = 1000,
            f => File.WriteAllText(Path.Combine(f.root, "pilot.abort"), ""),
            f => File.WriteAllText(Path.Combine(f.root, "sender.abort"), ""),
            f => Directory.CreateDirectory(Path.Combine(f.root, "receiver.abort")),
            f => File.WriteAllText(Path.Combine(f.root, "66", "pilot.abort"), ""),
            f => File.WriteAllText(Path.Combine(f.Folder, "sender.abort"), ""),
            f => f.Write("ready", "{}"), f => f.Write("prepare", "{}"),
            f => f.Write("capture", "{}"), f => f.Write("complete", f.Common),
            f => f.onSave = () => f.state = new string('d', 64),
            f => f.onSave = () => throw new IOException("failed save"),
            f => f.onSave = () => File.WriteAllText(Path.Combine(f.Folder, "receiver.png"), ""),
            f => f.onSave = () => File.WriteAllText(Path.Combine(f.root, "pilot.abort"), ""),
            f => f.timeOffset++, f => f.tickOffset++
        })
        {
            var f = new MansionTransactionTests();
            f.Ready();
            f.Write("capture", f.Common);
            change(f);
            f.ExpectAbort("invalid capture");
        }

        foreach (Action<MansionTransactionTests> change in new Action<MansionTransactionTests>[] {
            f => f.Write("complete", "{}"), f => f.Write("receiver", "{}"),
            f => f.Write("sender", f.Receipt(false)),
            f => f.Write("sender", f.Receipt(true).Replace("\"seed\":1", "\"seed\":null")),
            f => File.Delete(Path.Combine(f.Folder, "sender.json")),
            f => File.WriteAllText(Path.Combine(f.Folder, "receiver.png"), "changed"),
            f => File.WriteAllText(Path.Combine(f.Folder, "reference.exr"), "changed"),
            f => File.WriteAllText(Path.Combine(f.Folder, "reference.png"), "changed"),
            f => f.state = new string('d', 64)
        })
        {
            var f = new MansionTransactionTests();
            f.Saved();
            change(f);
            f.ExpectAbort("invalid completion");
        }

        var disconnected = new MansionTransactionTests();
        disconnected.Ready();
        disconnected.tx.Abort();
        disconnected.tx.Abort();
        Assert(!disconnected.tx.Frozen && disconnected.releases == 1 && !disconnected.Has("ack")
               && File.Exists(Path.Combine(disconnected.Folder, "receiver.abort")), "explicit abort");

        var future = new MansionTransactionTests();
        File.WriteAllText(Path.Combine(future.root, "66", "prepare.json"), run.Common);
        future.ExpectAbort("tick 66 before tick 0");
        Console.WriteLine("Mansion transaction CPU scenarios passed");
    }
}
