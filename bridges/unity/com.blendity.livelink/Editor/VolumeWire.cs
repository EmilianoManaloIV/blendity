// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;
using Map = System.Collections.Generic.Dictionary<string, object>;

namespace Blendity.LiveLink
{
    // One transaction per group. Keep the high water mark after a rejection or retirement.
    internal sealed class VolumeWire
    {
        internal ulong Sequence;
        internal readonly List<Map> Members = new List<Map>();
        readonly HashSet<string> ids = new HashSet<string>();
        int next, bytes;
        string metadata;
        internal bool Pending { get { return metadata != null; } }

        internal static void Check(bool ok)
        {
            if (!ok) throw new FormatException("Invalid or unresolved volume group");
        }

        internal static double Number(Map j, string key, double low, double high, bool integer = false)
        {
            double v = j.GetNumber(key, double.NaN);
            Check(v >= low && v <= high && (!integer || Math.Truncate(v) == v));
            return v;
        }

        internal static ulong Id(string s)
        {
            ulong n;
            Check(ulong.TryParse(s, out n) && n != 0 && n.ToString(CultureInfo.InvariantCulture) == s);
            return n;
        }

        // Preserve typed effective fields as data. Never resolve names to scripts or assets.
        internal static string Json(object value)
        {
            if (value is string s)
            {
                Check(s.IndexOf('\0') < 0);
                return "\"" + Regex.Replace(s, "[\"\\\\\\x00-\\x1f]", m => "\\u" + ((int)m.Value[0]).ToString("x4")) + "\"";
            }
            if (value is double d && !double.IsInfinity(d) && !double.IsNaN(d))
                return d.ToString("R", CultureInfo.InvariantCulture);
            if (value is bool b) return b ? "true" : "false";
            if (value is Map obj)
                return "{" + string.Join(",", obj.Select(k => Json(k.Key) + ":" + Json(k.Value))) + "}";
            if (value is List<object> a) return "[" + string.Join(",", a.Select(Json)) + "]";
            throw new FormatException("Unsupported volume value");
        }

        internal void Clear()
        {
            Members.Clear();
            ids.Clear();
            next = bytes = 0;
            metadata = null;
        }

        internal bool Append(Map j, int length)
        {
            int count = (int)Number(j, "count", 1, 256, true);
            Check(Number(j, "index", 0, count - 1, true) == next && j.Count == 20);
            bytes += length > 0 ? length : Encoding.UTF8.GetByteCount(Json(j));
            Check(bytes <= 16 * 1048576 && j.Get("members") is List<object>);
            var header = new Map(j);
            header.Remove("index");
            header.Remove("members");
            var signature = Json(header);
            if (next == 0) metadata = signature;
            Check(metadata == signature);
            var list = j.GetList("members");
            Check((list.Count > 0 || count == 1) && list.Count + Members.Count <= 65535);
            foreach (var item in list)
            {
                var m = item as Map;
                Check(m != null && ids.Add(m.GetString("id")) && m.Get("enabled") is bool);
                Id(m.GetString("id"));
                Id(m.GetString("owner"));
                string shape = m.GetString("shape");
                bool reference = shape == "all" || shape == "part";
                Check(reference || shape == "box" || shape == "convex");
                Check(m.Count == (reference ? 6 : 8));
                if (shape == "part") Id(m.GetString("part"));
                else Check(m.GetString("part") == "0");
                if (reference || m.GetString("source") != "0") Id(m.GetString("source"));
                if (!reference)
                {
                    var local = m.GetList("local");
                    Check(Vector(local, 16) && (double)local[3] == 0 && (double)local[7] == 0 &&
                        (double)local[11] == 0 && (double)local[15] == 1);
                    if (shape == "box")
                        Check(Vector(m.GetList("half"), 3) && m.GetList("half").All(x => (double)x > 0));
                    else
                        Check(m.GetList("vertices").Count >= 4 &&
                            m.GetList("vertices").All(v => Vector(v as List<object>, 3)));
                }
                Members.Add(m);
            }
            return ++next == count;
        }

        static bool Vector(List<object> list, int size)
        {
            return list != null && list.Count == size && list.All(v => v is double d && Math.Abs(d) <= float.MaxValue);
        }

        internal static BlendityVolumeEffect[] Effects(Map j)
        {
            Check(j.Get("profiles") is List<object> && j.Get("effects") is List<object>);
            var profiles = j.GetList("profiles");
            var keys = new HashSet<string>();
            Check(profiles.Count <= 65535 && profiles.All(k => k is string key && key.Length > 0 &&
                key.IndexOf('\0') < 0 && keys.Add(key)));
            var seen = new HashSet<string>();
            var result = new List<BlendityVolumeEffect>();
            foreach (var item in j.GetList("effects"))
            {
                var p = item as Map;
                string id = p.GetString("id");
                Id(id);
                Check(p.Count == 6 && keys.Contains(id) && seen.Add(id) && p.Get("label") is string &&
                    Encoding.UTF8.GetByteCount(p.GetString("label")) <= 256 &&
                    Regex.IsMatch(p.GetString("purpose"), @"\A[A-Za-z_][A-Za-z_0-9]{0,63}\z") &&
                    p.Get("key") is string &&
                    Regex.IsMatch(p.GetString("key"), @"\A[A-Za-z0-9_.:-]{0,128}\z"));
                var fields = p.GetDict("fields");
                Check(fields != null && fields.Count <= 64);
                foreach (var pair in fields)
                {
                    var f = pair.Value as Map;
                    Check(Regex.IsMatch(pair.Key, @"\A[A-Za-z_][A-Za-z_0-9]{0,63}\z") && f != null && f.Count == 2);
                    object v = f.Get("value");
                    switch (f.GetString("type"))
                    {
                        case "int": Number(f, "value", int.MinValue, int.MaxValue, true); break;
                        case "number": Check(v is double); break;
                        case "bool": Check(v is bool); break;
                        case "string": Check(v is string s && Encoding.UTF8.GetByteCount(s) <= 1024); break;
                        default: throw new FormatException("Unsupported profile field");
                    }
                }
                var effect = new BlendityVolumeEffect {
                    id = id, purpose = p.GetString("purpose"), key = p.GetString("key"),
                    version = Number(p, "version", 1, uint.MaxValue, true) == 1 ? 1 : 0, fieldsJson = Json(fields)
                };
                effect.valid = effect.version == 1;
                if (effect.purpose == "checkpoint" && fields.ContainsKey("once_per_session"))
                {
                    var once = fields.GetDict("once_per_session");
                    if (once.GetString("type") != "bool") effect.valid = false;
                    else effect.oncePerSession = once.GetBool("value");
                }
                if (effect.purpose == "trigger")
                {
                    bool Flag(string key, bool fallback)
                    {
                        if (!fields.ContainsKey(key)) return fallback;
                        var value = fields.GetDict(key);
                        if (value.GetString("type") == "bool") return value.GetBool("value");
                        effect.valid = false;
                        return fallback;
                    }
                    effect.enter = Flag("enter", true);
                    effect.exit = Flag("exit", true);
                    effect.stay = Flag("stay", false);
                    effect.oncePerVisit = Flag("once_per_visit", false);
                    var cooldown = fields.GetDict("cooldown");
                    if (cooldown != null)
                    {
                        double seconds = cooldown.GetNumber("value");
                        if (cooldown.GetString("type") != "number" || seconds < 0 || seconds > 86400)
                            effect.valid = false;
                        else effect.cooldown = (float)seconds;
                    }
                }
                result.Add(effect);
            }
            return result.ToArray();
        }
    }
}
