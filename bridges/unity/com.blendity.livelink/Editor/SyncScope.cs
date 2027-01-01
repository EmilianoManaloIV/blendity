// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.Collections.Generic;
using System.Globalization;
using Json = System.Collections.Generic.Dictionary<string, object>;

namespace Blendity.LiveLink
{
    // No Unity dependencies. A locally supplied scope is mandatory even for the first snapshot.
    internal sealed class SyncScope
    {
        public readonly string Pair;
        readonly string[] parts;
        readonly ReceiverSession receiver;
        public string Mode { get; private set; }
        public bool Ready { get { return Mode != null; } }

        internal static bool Token(string s)
        {
            if (string.IsNullOrEmpty(s) || s.Length > 128) return false;
            foreach (char c in s)
                if (!(c >= 'a' && c <= 'z' || c >= 'A' && c <= 'Z' || c >= '0' && c <= '9' ||
                      c == '-' || c == '_')) return false;
            return true;
        }

        public SyncScope(string pair, ReceiverSession receiver)
        {
            parts = pair.Split('/');
            if (parts.Length != 3 || !Array.TrueForAll(parts, Token))
                throw new FormatException("Paste the project/branch/scene pairing from Blendity.");
            Pair = pair;
            this.receiver = receiver;
        }

        public byte[] Hello(byte[] legacy, string pipeline)
        {
            // Retain AC2 and VG. Include legacy hints when space permits. Older extension messages do not carry the
            // paired material token or honor the scoped tombstone and inventory.
            bool atlas = receiver.Features.ContainsKey("bake127");
            bool reflection = receiver.Features.ContainsKey("lights") &&
                receiver.Features.ContainsKey("probes") && receiver.Features.ContainsKey("lighting126");
            receiver.Features.Clear();
            if (atlas) receiver.Features["ack"] = receiver.Features["atlas"] = receiver.Features["bake127"] = 1;
            receiver.Features["history127"] = receiver.Features["references127"] = receiver.Features["save1549"] = 1;
            receiver.Features["auto127"] = receiver.Features["enforce127"] = 1;
            receiver.Features["managed127"] = receiver.Features["alpha126"] = 1;
            receiver.Features["geometry126"] = receiver.Features["texture126"] = receiver.Features["recovery126"] = 1;
            string hello = System.Text.Encoding.UTF8.GetString(legacy).TrimEnd();
            hello = hello.Substring(0, hello.Length - 1) + ",\"png126\":true,\"pair126\":\"" + Pair + "\"}";
            return receiver.Hello(System.Text.Encoding.UTF8.GetBytes(hello), pipeline, reflection);
        }

        bool Matches(Json j)
        {
            return j != null && j.GetString("project") == parts[0] && j.GetString("branch") == parts[1] &&
                j.GetString("scene") == parts[2] && receiver.Scene == parts[2] && receiver.Bound;
        }

        public void Bind(Json j)
        {
            string mode = j.GetString("mode");
            if (Ready || !Matches(j) || !receiver.Matches(j) || j.ContainsKey("bin") ||
                !(mode == "protect" || mode == "automatic" || mode == "two_way"))
                throw new FormatException("Pairing mismatch. Check the local scope and reconnect.");
            Mode = mode;
        }

        public static ulong Number(string value)
        {
            ulong n;
            if (!ulong.TryParse(value, NumberStyles.None, CultureInfo.InvariantCulture, out n) ||
                n == 0 || value != n.ToString(CultureInfo.InvariantCulture)) throw new FormatException("Invalid synchronization number.");
            return n;
        }

        public static long Owner(string value)
        {
            ulong id = Number(value);
            if (id > 9007199254740991UL) throw new FormatException("Invalid owner.");
            return (long)id;
        }

        public HashSet<long> Inventory(Json j)
        {
            if (!Ready || !Matches(j) || !receiver.Matches(j) || Mode != j.GetString("mode") ||
                j.ContainsKey("bin") || !(j.Get("objects") is List<object>)) throw new FormatException("Bad inventory.");
            var ids = new HashSet<long>();
            foreach (var item in j.GetList("objects"))
                if (!ids.Add(Owner(item as string))) throw new FormatException("Duplicate inventory owner.");
            return ids;
        }

        public Json Envelope(Json frame)
        {
            var j = frame.GetDict("revision126");
            if (!Ready || !Matches(j) || frame.GetString("peer") != receiver.Peer ||
                frame.GetString("session") != receiver.Session || j.GetString("type") != "revision126" ||
                !Token(j.GetString("component")) || !(j.Get("asset") is string))
                throw new FormatException("Unpaired revision.");
            string type = frame.GetString("t"), op = j.GetString("op");
            long id = Owner(j.GetString("object"));
            if (type != "texture" && frame.GetNumber("id") != id) throw new FormatException("Owner mismatch.");
            if (type == "delete" || type == "restore126")
            {
                if (op != (type == "delete" ? "delete" : "restore") || j.GetString("component") != "root" ||
                    j.GetString("asset") != "" || frame.GetString("mode") != Mode || frame.ContainsKey("bin"))
                    throw new FormatException("Invalid root operation.");
            }
            else if (!(op == "preview" || op == "final" || op == "cancel") ||
                     !((type == "texture" && j.GetString("component").StartsWith("map_", StringComparison.Ordinal)) ||
                       (type == "mesh" && j.GetString("component") == "mesh" &&
                       j.GetString("asset") == "")))
                throw new FormatException("Invalid delivery.");
            Number(j.GetString("revision"));
            return j;
        }

        public static bool Advances(string last, Json j)
        {
            if (string.IsNullOrEmpty(last)) return true;
            string[] fields = last.Split('/');
            ulong prior = Number(fields[0]), next = Number(j.GetString("revision"));
            string op = j.GetString("op");
            return next > prior || (next == prior && fields.Length == 3 && fields[1] == "preview" &&
                fields[2] == j.GetString("component") && (op == "final" || op == "cancel"));
        }
    }
}
