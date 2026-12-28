// SPDX-License-Identifier: GPL-2.0-or-later
// Diagnostic v1, local trusted scratch only. This state machine has no Unity dependency.
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;

namespace Blendity.LiveLink
{
    internal sealed class MansionTransaction
    {
        readonly string root, session;
        readonly Action thaw;
        readonly Func<double> now;
        double deadline;
        string prepare, before, receipt, previousId, previousRevision;
        long sequence;
        bool closed;
        int tick;
        public bool Frozen { get; private set; }
        internal string CaptureId => previousId;
        public string DirectoryName => Path.Combine(root, tick == 0 ? "0" : "66");
        string FileName(string name) => Path.Combine(DirectoryName, name);
        static bool Present(string path) => File.Exists(path) || Directory.Exists(path);
        bool Has(string name) => Present(FileName(name));

        public MansionTransaction(string path, string liveSession, Func<double> clock, Action release)
        {
            Require(Path.IsPathFullyQualified(path) && !path.StartsWith(@"\\") && !path.StartsWith("//"), "local path");
            root = Path.GetFullPath(path);
            foreach (string folder in new[] { root, Path.Combine(root, "0"), Path.Combine(root, "66") })
                Require(Directory.Exists(folder) && (File.GetAttributes(folder) & FileAttributes.ReparsePoint) == 0, "scratch");
            session = liveSession;
            now = clock;
            thaw = release;
            deadline = now() + 120;
        }

        static void Require(bool ok, string reason)
        {
            if (!ok) throw new InvalidDataException("Mansion capture: " + reason);
        }

        static readonly UTF8Encoding Utf8 = new UTF8Encoding(false, true);
        static readonly Regex Hex = new Regex(@"\A[0-9a-f]{64}\z");
        const string Quoted = @"""(?:[^""\\\x00-\x1f]|\\(?:[""\\/bfnrt]|u[0-9a-fA-F]{4}))*""";
        const string Space = @"[ \t\r\n]*";
        static readonly Regex Field = new Regex(@"\G" + Space + "(" + Quoted + ")" + Space + ":" + Space +
            "(" + Quoted + @"|0|[1-9][0-9]*|null)" + Space + "([,}])" + Space);

        // Keep integer tokens exact. MiniJson alone represents numbers as doubles.
        static Dictionary<string, string> Parse(string raw)
        {
            var fields = new Dictionary<string, string>();
            var start = Regex.Match(raw, @"\A" + Space + "{");
            Require(start.Success, "object");
            int offset = start.Length;
            while (true)
            {
                var m = Field.Match(raw, offset);
                Require(m.Success, "flat JSON");
                string key = (string)MiniJson.Parse(m.Groups[1].Value);
                fields.Add(key, m.Groups[2].Value);
                offset += m.Length;
                if (m.Groups[3].Value == "}") break;
            }
            Require(offset == raw.Length, "trailing content");
            return fields;
        }

        static string Token(Dictionary<string, string> fields, string key)
        {
            string value = MiniJson.Parse(fields[key]) as string;
            Require(value != null && Regex.IsMatch(value, @"\A[!-~]{1,128}\z"), key);
            return value;
        }

        string Read(string name)
        {
            var file = new FileInfo(FileName(name));
            Require(file.Length <= 16384 && (file.Attributes & FileAttributes.ReparsePoint) == 0, name);
            return Utf8.GetString(File.ReadAllBytes(file.FullName));
        }

        void Match(string name, bool sender = false)
        {
            var expected = Parse(prepare);
            var actual = Parse(Read(name));
            Require(actual.Count == expected.Count + (sender ? 11 : 0), name);
            foreach (var pair in expected)
                Require(actual[pair.Key] == pair.Value, name + " " + pair.Key);
            if (!sender) return;
            Require(Token(actual, "state_before") == Token(actual, "state_after") &&
                Token(actual, "linear_sha256") == Hash(FileName("reference.exr")) &&
                Token(actual, "display_sha256") == Hash(FileName("reference.png")) &&
                actual["evaluated_tick"] == expected["tick"] && actual["shader_time_us"] == expected["time_us"] &&
                actual["samples"] == "1" && actual["seed"] == "1" && actual["exposure_ev"] == "0" &&
                Token(actual, "algorithm") == "path-center" && Token(actual, "view") == "Standard-sRGB", name);
        }

        void Prepare()
        {
            prepare = Read("prepare.json").Trim(' ', '\r', '\n', '\t');
            var fields = Parse(prepare);
            string id = Token(fields, "capture_id"), revision = Token(fields, "revision");
            long boundary = long.Parse(fields["sequence"], NumberStyles.None, CultureInfo.InvariantCulture);
            Require(fields.Count == 13 && fields["version"] == "1" && Token(fields, "scene") == "mansion" &&
                Token(fields, "session") == session && Token(fields, "camera") == "12" &&
                Regex.IsMatch(id, @"\A[0-9a-f]{32}\z") && id != previousId && revision != previousRevision &&
                boundary > sequence && fields["tick"] == (tick == 0 ? "0" : "66") &&
                fields["time_us"] == (tick == 0 ? "0" : "1100000") &&
                fields["rate_num"] == "60" && fields["rate_den"] == "1" &&
                Token(fields, "eye") == "Mono" && Token(fields, "policy") == "center1-ev0-v1", "identity");
            sequence = boundary;
            previousId = id;
            previousRevision = revision;
        }

        public static string Hash(string path)
        {
            using (var sha = SHA256.Create())
            using (var stream = File.OpenRead(path))
            {
                Require(stream.Length > 0, path);
                return BitConverter.ToString(sha.ComputeHash(stream)).Replace("-", "").ToLowerInvariant();
            }
        }

        static void Publish(string path, string text)
        {
            string temp = path + "." + Guid.NewGuid().ToString("N");
            File.WriteAllText(temp, text, Utf8);
            File.Move(temp, path);
        }

        public void Check()
        {
            Require(!closed && now() < deadline, "closed or timed out");
            if (tick == 0)
                foreach (string phase in new[] { "prepare", "ready", "capture", "sender", "receiver", "complete", "ack" })
                    Require(!Present(Path.Combine(root, "66", phase + ".json")), "premature 66");
            foreach (string folder in new[] { "", "0", "66" })
                foreach (string name in new[] { "sender.abort", "receiver.abort", "pilot.abort" })
                    Require(!Present(Path.Combine(root, folder, name)), name);
        }

        public void Abort()
        {
            if (closed) return;
            closed = true;
            try { if (!Has("receiver.abort")) Publish(FileName("receiver.abort"), "aborted"); }
            finally { Release(); }
        }

        void Release()
        {
            if (!Frozen) return;
            Frozen = false;
            thaw();
        }

        string Receipt(string after, int evaluated, int micros)
        {
            Require(before == after && Hex.IsMatch(after) && evaluated == tick &&
                micros == (tick == 0 ? 0 : 1100000), "state or clock changed");
            return prepare.Substring(0, prepare.Length - 1) +
                ",\"state_before\":\"" + before + "\",\"state_after\":\"" + after +
                "\",\"linear_sha256\":\"" + Hash(FileName("receiver.linear.rgb")) +
                "\",\"display_sha256\":\"" + Hash(FileName("receiver.png")) +
                "\",\"evaluated_tick\":" + evaluated + ",\"shader_time_us\":" + micros +
                ",\"samples\":1,\"algorithm\":\"urp-center\",\"seed\":null,\"exposure_ev\":0,\"view\":\"Standard-sRGB\"}";
        }

        // Called on the editor thread. The caller supplies the actual drained socket boundary,
        // a guarded state observer and the single-pass, calibrated URP capture.
        public bool Advance(long applied, Func<int, bool> settled, Action<int> freeze,
                            Func<string> observe, Func<string, string, (int tick, int micros)> save)
        {
            try
            {
                Check();
                Require(!Has("ack.json"), "stale acknowledgement");
                if (!Frozen)
                {
                    Require(!Has("ready.json") && !Has("capture.json") && !Has("receiver.json") &&
                        !Has("sender.json") && !Has("complete.json"), "out of order");
                    if (!Has("prepare.json") && prepare == null) return false;
                    if (prepare == null) Prepare();
                    Match("prepare.json");
                    Require(applied <= sequence, "stale sequence");
                    if (applied < sequence || !settled(tick)) return false;
                    Frozen = true;
                    freeze(tick);
                    before = observe();
                    Check();
                    Require(Hex.IsMatch(before) && !Has("capture.json") && !Has("complete.json") &&
                        !Has("sender.json"), "premature capture");
                    Publish(FileName("ready.json"), prepare);
                    return false;
                }

                Require(applied == sequence && observe() == before, "changed while frozen");
                Match("prepare.json");
                Match("ready.json");
                if (!Has("capture.json"))
                {
                    Require(receipt == null && !Has("sender.json") && !Has("complete.json"), "missing capture");
                    return false;
                }
                Match("capture.json");
                if (receipt == null)
                {
                    Require(!Has("complete.json") && !Has("receiver.json"), "premature completion");
                    var clock = save(DirectoryName, previousId);
                    receipt = Receipt(observe(), clock.tick, clock.micros);
                    Check();
                    Match("capture.json");
                    Require(!Has("complete.json"), "early completion");
                    Publish(FileName("receiver.json"), receipt);
                    return false;
                }
                if (!Has("complete.json")) return false;
                Match("complete.json");
                Match("sender.json", true);
                Require(Read("receiver.json") == receipt && receipt == Receipt(observe(), tick, tick == 0 ? 0 : 1100000),
                    "receiver evidence changed");
                Require(observe() == before, "changed before release");
                Check();
                Publish(FileName("ack.json"), prepare);
                Release();
                if (tick == 66)
                {
                    closed = true;
                    return true;
                }
                tick = 66;
                receipt = prepare = null;
                deadline = now() + 120;
                return false;
            }
            catch { Abort(); throw; }
        }
    }
}
