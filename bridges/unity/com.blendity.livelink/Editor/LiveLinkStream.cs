// SPDX-License-Identifier: GPL-2.0-or-later
// blendity-livelink/1 framing (docs/LIVELINK.md): one JSON object a line, then the "bin" bytes it announces. No
// UnityEngine here (and C# 5 syntax), so the same code reads a socket in the Editor and a recorded stream in a test.
using System;
using System.Collections.Generic;
using System.Text;

namespace Blendity.LiveLink
{
    public sealed class LiveLinkMessage
    {
        public Dictionary<string, object> Json;
        public byte[] Bin;
        internal string ColliderDigest;
        internal int VolumeBytes;
        internal bool VerifiedTransfer;

        public string Type { get { return Json.GetString("t"); } }
    }

    /// <summary>Bytes in (Feed), whole messages out (Next).</summary>
    public sealed class LiveLinkStream
    {
        byte[] buf = new byte[1 << 16];
        int start, end;

        public int PendingBytes { get { return end - start; } }

        public void Feed(byte[] data, int count)
        {
            if (end + count > buf.Length)
            {
                if (end - start + count <= buf.Length)
                    Compact();
                else
                {
                    var bigger = new byte[Math.Max(buf.Length * 2, end - start + count)];
                    Buffer.BlockCopy(buf, start, bigger, 0, end - start);
                    end -= start;
                    start = 0;
                    buf = bigger;
                }
            }
            Buffer.BlockCopy(data, 0, buf, end, count);
            end += count;
        }

        void Compact()
        {
            Buffer.BlockCopy(buf, start, buf, 0, end - start);
            end -= start;
            start = 0;
        }

        // Blendity reserves 4 KiB of the 4 MiB line for the envelope around
        // a six-face reflection capture (a126_probes_1200.cpp).
        static bool LargeReflection(Dictionary<string, object> json)
        {
            if (json.GetString("t") != "ll125_lights" || json.GetString("feature") != "lights" ||
                json.ContainsKey("bin") || json.ContainsKey("revision126")) return false;
            var body = json.GetDict("body");
            if (body.GetString("type") != "probe" || body.GetNumber("kind") != 1 ||
                body.GetBool("retire")) return false;
            return ValidReflectionCapture(body);
        }

        // Small captures take the ordinary framing path. Check the same contract
        // again in the receiver before allocating a texture or changing a probe.
        internal static bool ValidReflectionCapture(Dictionary<string, object> body)
        {
            var capture = body.GetDict("capture");
            if (capture.GetString("format") != "cube_rgb" || capture.GetString("source") != "blendity" ||
                body.GetString("revision") == "" || capture.GetString("revision") != body.GetString("revision"))
                return false;
            double size = capture.GetNumber("size");
            if (size != 16 && size != 32 && size != 64 && size != 128) return false;
            int count = 6 * (int)size * (int)size;
            var data = capture.GetList("data");
            if (body.GetNumber("resolution") != size || capture.GetNumber("count") != count ||
                data.Count != count * 3) return false;
            foreach (var value in data)
                if (!(value is double) || !((double)value >= 0 && (double)value <= float.MaxValue))
                    return false;
            return true;
        }

        /// <summary>The next complete message, or null until more bytes arrive.</summary>
        public LiveLinkMessage Next()
        {
            int nl = Array.IndexOf(buf, (byte)'\n', start, end - start);
            if (nl < 0)
                return null;
            const string prefix = "{\"t\":\"colliderSet\"";
            bool set = nl - start >= prefix.Length;
            for (int i = 0; set && i < prefix.Length; ++i) set = buf[start + i] == prefix[i];
            if (set && nl - start > 1048576) throw new FormatException("Oversize colliderSet");
            string line = Encoding.UTF8.GetString(buf, start, nl - start);
            var json = MiniJson.Parse(line, set) as Dictionary<string, object>;
            if (json == null)
                throw new FormatException("a Live Link line that isn't a JSON object");
            if (json.GetString("t") == "collider" && nl - start > 1048576)
                throw new FormatException("Oversize collider");
            int volumeBytes = 0;
            if (json.GetString("t") == "vg1")
            {
                volumeBytes = nl - start;
                if (volumeBytes > 1048576 || json.ContainsKey("bin"))
                    throw new FormatException("Invalid vg1 framing");
                json = (Dictionary<string, object>)MiniJson.Parse(
                    new UTF8Encoding(false, true).GetString(buf, start, volumeBytes), true);
            }
            string digest = null;
            if (json.GetString("t") == "colliderSet")
            {
                if (nl - start > 1048576 || json.ContainsKey("bin"))
                    throw new FormatException("Invalid colliderSet framing");
                if (!set) MiniJson.Parse(line, true); // Alternate key order still needs integer token checks.
                using (var hash = System.Security.Cryptography.SHA256.Create())
                    digest = Convert.ToBase64String(hash.ComputeHash(buf, start, nl - start));
            }
            string type = json.GetString("t");
            if (type == "ll125" || type.StartsWith("ll125_", StringComparison.Ordinal) ||
                json.ContainsKey("revision126") || type == "sync126" || type == "inventory126" ||
                type == "referencePoll127")
            {
                if (nl - start > (4 << 20) || (nl - start > (1 << 20) && !LargeReflection(json)))
                    throw new FormatException("Oversize extension");
                json = (Dictionary<string, object>)MiniJson.Parse(
                    new UTF8Encoding(false, true).GetString(buf, start, nl - start), true, true);
            }
            double length = json.GetNumber("bin", 0);
            if ((json.ContainsKey("bin") && !(json.Get("bin") is double)) || length < 0 ||
                length > int.MaxValue || length != (int)length ||
                (type == "ll125_chunk" && length > 131072) ||
                (type.StartsWith("ll125_", StringComparison.Ordinal) && length > (64 << 20)) ||
                (type == "ll125" && json.ContainsKey("bin")))
                throw new FormatException("Invalid Live Link binary size");
            if (json.GetString("t") == "lightmap" && !(length > 0 && length <= 2048 * 2048 * 12 && length == (int)length))
                throw new FormatException("Invalid Live Link lightmap size");
            int need = (int)length;
            if (end - (nl + 1) < need)
                return null;
            var bin = new byte[need];
            Buffer.BlockCopy(buf, nl + 1, bin, 0, need);
            start = nl + 1 + need;
            return new LiveLinkMessage { Json = json, Bin = bin, VolumeBytes = volumeBytes, ColliderDigest = digest };
        }
    }
    // One per socket. Never carry partial data or permissions into another connection.
    internal sealed class ReceiverSession
    {
        public string Peer { get; private set; }

        public ReceiverSession(string peer = null)
        {
            // Keep all 128 GUID bits while fitting the paired bake offer.
            Peer = peer ?? "unity-" + Convert.ToBase64String(Guid.NewGuid().ToByteArray())
                .TrimEnd('=').Replace('+', '-').Replace('/', '_');
            if (!Token(Peer, 64, "._:-")) throw new FormatException("Invalid Unity peer");
        }
        public string Scene = "", Session = "", Report = "";
        public readonly Dictionary<string, int> Features = new Dictionary<string, int>();
        public bool Bound { get { return Session.Length != 0; } }
        internal bool HasPendingTransfer => jobs.Count != 0;
        bool reflectionOnly;

        static bool Token(string value, int max, string extra)
        {
            if (value.Length == 0 || value.Length > max) return false;
            foreach (char c in value)
                if (!(c >= 'A' && c <= 'Z' || c >= 'a' && c <= 'z' || c >= '0' && c <= '9'
                    || extra.IndexOf(c) >= 0)) return false;
            return true;
        }

        public byte[] Hello(byte[] legacy, string pipeline, bool reflection = false)
        {
            Features.Add("unity_" + pipeline, 1);
            Features.Add("transport", 1);
            string line = Encoding.UTF8.GetString(legacy).TrimEnd();
            line = line.Substring(0, line.Length - 1) + ",\"ll125\":\"1|" + Peer + "|ready|";
            string separator = "";
            foreach (var item in Features)
            {
                if (!Token(item.Key, 32, "._:-") || item.Value < 1 || item.Value > 65535)
                    throw new FormatException("Invalid Unity Live Link capability");
                line += separator + item.Key + "=" + item.Value;
                separator = ",";
            }
            if (Features.ContainsKey("geometry126") && Features.ContainsKey("bake127"))
                line = line.Replace(",\"lightmaps\"", "");
            var bytes = Encoding.UTF8.GetBytes(line + "\"}\n");
            // Paired revisions do not use the legacy skins/lightmap lanes.
            // Drop those hints and the pipeline hint only if the full offer won't fit.
            if (bytes.Length > 512 && (Features.ContainsKey("auto127") || Features.ContainsKey("history127")))
            {
                line = line.Replace(",\"caps\":[\"skins\"]", "").Replace(",\"caps\":[\"skins\",\"lightmaps\"]", "")
                           .Replace(",unity_" + pipeline + "=1", "");
                Features.Remove("unity_" + pipeline);
                bytes = Encoding.UTF8.GetBytes(line + "\"}\n");
            }
            // Long real project/branch/scene IDs take priority over the
            // optional version label. Keep the negotiated bake and save lanes.
            if (bytes.Length > 512 && Features.ContainsKey("save1549"))
            {
                line = line.Replace(",\"bridge\":\"" + LiveLinkDiscovery.BridgeVersion + "\"", "");
                bytes = Encoding.UTF8.GetBytes(line + "\"}\n");
            }
            if (bytes.Length > 512 && Features.ContainsKey("save1549"))
            {
                // The version suffix is informational. The receiver uses the
                // engine name for routing and the capability map for features.
                const string app = "\"app\":\"Unity ";
                int start = line.IndexOf(app, StringComparison.Ordinal);
                int end = start < 0 ? -1 : line.IndexOf('"', start + app.Length);
                if (end >= 0)
                {
                    int suffix = start + app.Length - 1;
                    line = line.Remove(suffix, end - suffix);
                    bytes = Encoding.UTF8.GetBytes(line + "\"}\n");
                }
            }
            if (bytes.Length > 512 && Features.Remove("bake127"))
            {
                Features.Remove("transport");
                Features.Remove("unity_" + pipeline);
                if (Features.ContainsKey("geometry126"))
                {
                    Features.Remove("atlas");
                    Features.Remove("ack");
                }
                return Hello(legacy, pipeline, reflection);
            }
            if (bytes.Length > 512) throw new FormatException("Live Link hello exceeds peer limit");
            if (reflection)
            {
                // Keep the original capabilities, including the bake lanes. The
                // full GUID is already stored in SessionState before negotiation.
                string compact = line + ",rp=1\"}\n";
                string peer = Peer;
                if (Encoding.UTF8.GetByteCount(compact) > 512 && Peer.Length == 28 &&
                    Peer.StartsWith("unity-", StringComparison.Ordinal))
                {
                    peer = Peer.Substring(6);
                    compact = compact.Replace("|" + Peer + "|ready|", "|" + peer + "|ready|");
                }
                if (Encoding.UTF8.GetByteCount(compact) <= 512)
                {
                    Peer = peer;
                    reflectionOnly = true;
                    Features["lights"] = Features["probes"] = Features["lighting126"] = 1;
                    bytes = Encoding.UTF8.GetBytes(compact);
                }
            }
            return bytes;
        }

        public void Clear()
        {
            Scene = Session = "";
            jobs.Clear();
            staged = 0;
        }

        public bool Matches(Dictionary<string, object> j)
        {
            return Bound && j.GetString("peer") == Peer && j.GetString("scene") == Scene &&
                j.GetString("session") == Session;
        }

        static bool HasRevision(Dictionary<string, object> j)
        {
            return j.ContainsKey("revision126") || j.GetString("type") == "revision126";
        }

        bool Supported(Dictionary<string, object> j)
        {
            if (HasRevision(j)) return false; // Includes reassembled transfers.
            int version;
            string feature = j.GetString("feature");
            if (feature == "transport" || feature.StartsWith("unity_", StringComparison.Ordinal)) return false;
            string type = j.GetString("t");
            if (reflectionOnly && feature == "lights")
            {
                var body = j.GetDict("body");
                if (body.GetString("type") != "probe" || body.GetNumber("kind") != 1) return false;
            }
            if (type != "ll125_" + feature &&
                !(type == "ll125_material" && feature == "materials") &&
                !((type == "ll125_edit_base" || type == "ll125_ack") && feature == "edits")) return false;
            return Matches(j) && Features.TryGetValue(feature, out version)
                && j.GetNumber("v") == version && (!j.ContainsKey("version") || j.GetNumber("version") == version);
        }

        LiveLinkMessage Reject(string reason)
        {
            Report = reason;
            return null;
        }

        public LiveLinkMessage Receive(LiveLinkMessage m)
        {
            var j = m.Json;
            // The legacy scene stream has no trusted project/branch binding. Do not
            // downgrade a negotiated preview, tombstone or restore into a legacy edit.
            if (HasRevision(j))
                throw new FormatException("Revision scope unavailable. Reconnect with legacy scene updates.");
            if (m.Type == "sync")
            {
                jobs.Clear();
                staged = 0;
            }
            if (m.Type == "ll125")
            {
                Clear();
                if (j.GetNumber("v") != 1 || j.GetString("peer") != Peer || !j.GetBool("ready")
                    || j.ContainsKey("bin") || !Token(j.GetString("scene"), 128, "_-")
                    || !Token(j.GetString("session"), 64, "._:-"))
                    return Reject("Session unavailable. Reconnect to refresh capabilities.");
                Scene = j.GetString("scene");
                Session = j.GetString("session");
                Report = "";
                return null;
            }
            if (m.Type == "ll125_chunk")
                return Matches(j) && Features.ContainsKey("transport") ? Chunk(m) : Reject("Stale transfer");
            if (m.Type.StartsWith("ll125_", StringComparison.Ordinal))
                return Supported(j) ? m : Reject("Stale or unsupported extension");
            return m;
        }

        const int Limit = 64 << 20;
        sealed class Job
        {
            public byte[] Data;
            public string Revision;
            public uint Expected, Check = uint.MaxValue;
            public int Offset;
        }
        readonly Dictionary<string, Job> jobs = new Dictionary<string, Job>();
        int staged;

        static readonly uint[] Table = CrcTable();
        static uint[] CrcTable()
        {
            var table = new uint[256];
            for (uint i = 0; i < 256; i++)
            {
                uint v = i;
                for (int bit = 0; bit < 8; bit++) v = (v >> 1) ^ ((v & 1) == 0 ? 0u : 0xedb88320u);
                table[i] = v;
            }
            return table;
        }

        internal static uint Crc32(byte[] data)
        {
            uint crc = uint.MaxValue;
            foreach (byte x in data) crc = Table[(crc ^ x) & 255] ^ (crc >> 8);
            return ~crc;
        }

        static bool VolumeNumber(object value)
        {
            return value is double && Math.Abs((double)value) <= float.MaxValue;
        }

        internal static bool VolumeSettings(Dictionary<string, object> j, out bool sourceBake)
        {
            sourceBake = false;
            foreach (var key in new[] { "dynamic", "additive", "bake", "bake_in_blendity", "adaptive" })
                if (!(j.Get(key) is bool)) return false;
            foreach (var key in new[] { "intensity", "smooth_blending", "exposure", "shadows", "highlights", "voxels_per_unit" })
                if (!VolumeNumber(j.Get(key))) return false;
            var color = j.GetList("color");
            var grid = j.GetList("resolution");
            if (color.Count != 3 || grid.Count != 3 || j.GetNumber("voxels_per_unit") <= 0) return false;
            for (int i = 0; i < 3; i++)
            {
                double axis = grid[i] is double ? (double)grid[i] : 0;
                if (!VolumeNumber(color[i]) || !(axis >= 1 && axis <= 65536 && axis == (int)axis)) return false;
            }
            if (j.GetBool("bake_in_blendity") && j.GetBool("bake")) return false;
            sourceBake = j.GetBool("bake_in_blendity");
            return true;
        }

        // Check the entire payload before refreshing the destination package.
        internal static string CheckVolumeBake(Dictionary<string, object> j, byte[] bin)
        {
            var rotation = j.GetList("rotation");
            if (rotation.Count != 4) return "missing bake rotation";
            double norm = 0;
            foreach (var part in rotation)
            {
                if (!(part is double)) return "invalid bake rotation";
                norm += (double)part * (double)part;
            }
            if (!(Math.Abs(norm - 1) <= .001)) return "invalid bake rotation";
            var grid = j.GetList("resolution");
            if (grid.Count != 3) return "missing volume grid";
            foreach (var axis in grid)
            {
                double value = axis is double ? (double)axis : 0;
                if (!(value >= 1 && value <= 65536 && value == (int)value))
                    return "invalid volume grid";
            }
            double checksum = j.GetNumber("crc", -1);
            if (!(checksum >= 0 && checksum <= uint.MaxValue && checksum == (uint)checksum))
                return "invalid volume checksum";
            long n = (long)(double)grid[0] * (long)(double)grid[1] * (long)(double)grid[2];
            if (bin == null || n < 1 || bin.LongLength != n * 13 * 4)
                return "its data isn't its grid's size";
            if (Crc32(bin) != (uint)checksum)
                return "its data doesn't match its checksum";
            for (int i = 0; i < bin.Length; i += 4)
                if (float.IsNaN(BitConverter.ToSingle(bin, i)) || float.IsInfinity(BitConverter.ToSingle(bin, i)))
                    return "it holds a value that isn't a number";
            return null;
        }

        LiveLinkMessage Chunk(LiveLinkMessage m)
        {
            var j = m.Json;
            string key = j.GetString("key"), revision = j.GetString("rev");
            double total = j.GetNumber("total"), raw = j.GetNumber("raw"), crc = j.GetNumber("crc", -1);
            double offset = j.GetNumber("offset", -1);
            ulong rev;
            if (!Token(key, 640, "_-.:/") || !ulong.TryParse(revision, out rev) || rev == 0 ||
                rev.ToString() != revision || total < 1 || total > Limit || total != (int)total ||
                raw < 1 || raw > 65536 || raw != (int)raw || crc < 0 || crc > uint.MaxValue ||
                crc != (uint)crc || offset < 0 || offset + raw > total || m.Bin.Length > 131072)
                return Reject("Invalid transfer limits");
            // Validate the entire run before reserving storage or replacing a staged revision.
            bool encoded = j.GetString("codec") == "rle";
            if (encoded && m.Bin.Length % 2 == 0)
            {
                int size = 0;
                for (int i = 0; i < m.Bin.Length; i += 2)
                {
                    if (m.Bin[i] == 0) return Reject("Invalid run");
                    size += m.Bin[i];
                }
                if (size != raw) return Reject("Wrong decoded size");
            }
            else if (j.GetString("codec") != "raw" || m.Bin.Length != raw)
                return Reject("Invalid transfer codec");
            Job job;
            jobs.TryGetValue(key, out job);
            if (offset == 0)
            {
                if (job != null && rev < ulong.Parse(job.Revision)) return Reject("Older revision");
                if (job != null && job.Revision == revision && (job.Expected != crc || job.Data.Length != total))
                    return Reject("Inconsistent restart");
                int retained = staged - (job == null ? 0 : job.Data.Length);
                if ((job == null && jobs.Count >= 64) || retained + total > Limit)
                    return Reject("Transfer queue full");
                jobs[key] = job = new Job { Data = new byte[(int)total], Revision = revision, Expected = (uint)crc };
                staged = retained + (int)total;
            }
            if (job == null || job.Offset != offset || job.Revision != revision ||
                job.Data.Length != total || job.Expected != crc) return Reject("Inconsistent transfer");
            int next = job.Offset + (int)raw;
            if (!encoded) Buffer.BlockCopy(m.Bin, 0, job.Data, job.Offset, (int)raw);
            else
            {
                int pos = job.Offset;
                for (int i = 0; i < m.Bin.Length; i += 2)
                    for (int n = m.Bin[i]; n > 0; n--) job.Data[pos++] = m.Bin[i + 1];
            }
            for (; job.Offset < next; job.Offset++)
                job.Check = Table[(job.Check ^ job.Data[job.Offset]) & 255] ^ (job.Check >> 8);
            if (next != total) return null;
            jobs.Remove(key);
            staged -= next;
            if (~job.Check != job.Expected) return Reject("Transfer checksum mismatch");
            int nl = Array.IndexOf(job.Data, (byte)10, 0, Math.Min(next, 1048576));
            if (nl < 0) return Reject("Missing transfer header");
            var inner = MiniJson.Parse(new UTF8Encoding(false, true).GetString(job.Data, 0, nl), true, true)
                as Dictionary<string, object>;
            if (inner == null || !inner.GetString("t").StartsWith("ll125_", StringComparison.Ordinal)
                || inner.GetString("t") == "ll125_chunk" || inner.ContainsKey("bin") || !Supported(inner))
                return Reject("Unsupported inner message");
            string feature = inner.GetString("feature");
            if ((feature == "assets" || feature == "atlas") &&
                (inner.GetString("revision") != revision ||
                key != (feature == "assets" ? "assets/" + inner.GetString("owner") : "atlas")))
                return Reject("Transfer identity mismatch");
            byte[] data = new byte[next - nl - 1];
            Buffer.BlockCopy(job.Data, nl + 1, data, 0, data.Length);
            return new LiveLinkMessage { Json = inner, Bin = data, VerifiedTransfer = true };
        }
    }
}
