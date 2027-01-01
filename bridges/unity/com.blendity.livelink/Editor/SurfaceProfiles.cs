// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.Collections.Generic;
using UnityEngine;
using Json = System.Collections.Generic.Dictionary<string, object>;

namespace Blendity.LiveLink
{
    // Pure RGBA8 operations shared with the CPU fixture.
    public static class SurfaceBytes
    {
        public static byte Scale(byte value, float factor)
        {
            if (!(factor >= 0 && factor <= 1)) throw new FormatException("Expected unit factor");
            return (byte)Math.Round(value * (double)factor, MidpointRounding.AwayFromZero);
        }

        public static byte Smooth(byte rough, float factor) => (byte)(255 - Scale(rough, factor));
        public static byte Green(byte value, bool flip) => flip ? (byte)(255 - value) : value;
        public static byte Alpha(byte color, byte opacity) => (byte)((color * opacity + 127) / 255);

        public static int Integer(double value, int min, int max)
        {
            if (!(value >= min && value <= max && value == Math.Truncate(value)))
                throw new FormatException("Invalid material index or channel");
            return (int)value;
        }
    }

    // Inputs are already resolved by the receiver. No path access or changes to imported assets.
    internal sealed class SurfaceProfiles
    {
        internal struct Map
        {
            public Texture2D Texture;
            public int Component;
            public bool Flip;
            public uint Revision;
        }

        internal sealed class Input
        {
            public string Name = "", Pipeline = "builtin", Alpha = "OPAQUE";
            public float Metallic, Roughness = .5f, Cutoff = .5f, Height, Mid = .5f;
            public Color Base = Color.white, Emission = Color.black;
            public bool DoubleSided, Toon;
            public Vector2 Scale = Vector2.one, Offset;
            public Map ColorMap, Metal, Rough, AO, Opacity, Normal, Relief, Glow;
        }

        internal static string ShaderName(string pipeline)
        {
            switch (pipeline)
            {
                case "builtin": return "Standard";
                case "urp": return "Universal Render Pipeline/Lit";
                case "hdrp": return "HDRP/Lit";
                default: throw new FormatException("Unsupported pipeline. Choose a local material.");
            }
        }

        sealed class Entry
        {
            public Input Source;
            public Material Value;
            public Shader Shader;
            public string Report, Token;
            string state;
            readonly Dictionary<int, (Texture, uint, FilterMode, TextureWrapMode, TextureWrapMode, TextureWrapMode, int, float)>
                maps = new Dictionary<int, (Texture, uint, FilterMode, TextureWrapMode, TextureWrapMode, TextureWrapMode, int, float)>();

            static (Texture, uint, FilterMode, TextureWrapMode, TextureWrapMode, TextureWrapMode, int, float) MapState(Texture map)
                => (map, map.updateCount, map.filterMode, map.wrapModeU, map.wrapModeV, map.wrapModeW, map.anisoLevel, map.mipMapBias);

            public void CaptureDisplay()
            {
                state = UnityEditor.EditorJsonUtility.ToJson(Value);
                maps.Clear();
                foreach (int id in Value.GetTexturePropertyNameIDs())
                {
                    var map = Value.GetTexture(id);
                    maps.Add(id, map ? MapState(map) : default);
                }
            }

            public bool DisplayMatches()
            {
                if (string.IsNullOrEmpty(state) || state != UnityEditor.EditorJsonUtility.ToJson(Value)) return false;
                foreach (var pair in maps)
                {
                    var map = Value.GetTexture(pair.Key);
                    if (!pair.Value.Equals(map ? MapState(map) : default)) return false;
                }
                return true;
            }
        }

        readonly Dictionary<int, Entry> entries = new Dictionary<int, Entry>();

        static bool Same(Input a, Input b)
        {
            return a.Name == b.Name && a.Pipeline == b.Pipeline && a.Alpha == b.Alpha && a.Metallic == b.Metallic &&
                a.Roughness == b.Roughness && a.Cutoff == b.Cutoff && a.Height == b.Height && a.Mid == b.Mid &&
                a.Base.Equals(b.Base) && a.Emission.Equals(b.Emission) && a.DoubleSided == b.DoubleSided &&
                a.Toon == b.Toon && a.Scale.Equals(b.Scale) && a.Offset.Equals(b.Offset) &&
                a.ColorMap.Equals(b.ColorMap) && a.Metal.Equals(b.Metal) && a.Rough.Equals(b.Rough) &&
                a.AO.Equals(b.AO) && a.Opacity.Equals(b.Opacity) && a.Normal.Equals(b.Normal) &&
                a.Relief.Equals(b.Relief) && a.Glow.Equals(b.Glow);
        }

        static bool Matches(Entry entry, Input input)
        {
            return entry != null && entry.Value && entry.Value.shader == entry.Shader && Same(entry.Source, input);
        }

        Entry FindShared(Input input)
        {
            foreach (var candidate in entries.Values)
                if (Matches(candidate, input)) return candidate;
            return null;
        }

        internal bool TryGet(int key, Input input, Material current, out Material result, out string report,
            List<UnityEngine.Object> created = null, bool paired = false, string token = null)
        {
            result = current;
            entries.TryGetValue(key, out Entry old);
            if (current && (old == null || current != old.Value || current.shader != old.Shader))
            {
                report = "Local material or shader retained.";
                return false;
            }
            List<UnityEngine.Object> staged = null;
            try
            {
                // Paired keys own their displayed surfaces even when two
                // sources send identical inputs and transport texture aliases.
                var candidate = paired ? old : FindShared(input);
                if (candidate != null && (!paired || (candidate.Token == token &&
                    Matches(candidate, input) && candidate.DisplayMatches())))
                {
                    if (!paired) entries[key] = candidate;
                    result = candidate.Value;
                    report = candidate.Report;
                    return true;
                }
                staged = new List<UnityEngine.Object>();
                var shader = Shader.Find(ShaderName(input.Pipeline));
                if (!shader || !shader.isSupported) throw new FormatException("Install the active pipeline Lit shader.");
                var material = new Material(shader) { name = string.IsNullOrWhiteSpace(input.Name) ? "Blendity surface " + key : input.Name };
                staged.Add(material);
                report = Configure(material, input, staged);
                var entry = new Entry { Source = input, Value = material, Shader = shader, Report = report, Token = token };
                if (paired) entry.CaptureDisplay();
                entries[key] = entry;
                created?.AddRange(staged);
                result = material;
                return true;
            }
            catch (Exception e)
            {
                if (staged != null)
                    foreach (var item in staged) UnityEngine.Object.DestroyImmediate(item);
                report = e.Message;
                return false;
            }
        }

        internal void Rebind(int key, Material material)
        {
            // The displayed copy has its own texture references and revisions.
            // The transport input can stay unchanged while an artist edits it.
            var entry = entries[key];
            entry.Value = material;
            entry.CaptureDisplay();
        }

        // Rebind can keep an identical displayed texture while the new transport
        // alias names a fresh copy. Only direct maps share their source sampler.
        internal Texture SamplerSource(int key, string channel, Texture2D source)
        {
            if (!entries.TryGetValue(key, out var entry) || !entry.Value) return source;
            var input = entry.Source;
            bool hd = input.Pipeline == "hdrp";
            string property;
            if (channel == "Base Map" && input.ColorMap.Texture == source && !input.Opacity.Texture)
                property = hd ? "_BaseColorMap" : input.Pipeline == "builtin" ? "_MainTex" : "_BaseMap";
            else if (channel == "Emission Map" && input.Glow.Texture == source && input.Emission.maxColorComponent > 0)
                property = hd ? "_EmissiveColorMap" : "_EmissionMap";
            else return source;
            var displayed = entry.Value.GetTexture(property);
            return displayed ? displayed : source;
        }

        sealed class Pixels
        {
            readonly Color32[] data;
            readonly int channel;
            public Pixels(Map map, int width, int height)
            {
                if (!map.Texture) return;
                if (map.Texture.width != width || map.Texture.height != height)
                    throw new FormatException("Bake packed channels at matching resolution.");
                data = map.Texture.GetPixels32();
                channel = map.Component;
            }

            public Color32 ColorAt(int i) => data == null ? new Color32(255, 255, 255, 255) : data[i];
            public byte At(int i) => ColorAt(i)[channel];
        }

        // Each group can have its own dimensions. Only combine texels on an identical grid.
        static Texture2D Pack(List<UnityEngine.Object> staged, Input s, string group, Map first,
                              Map second = default, Map third = default)
        {
            Texture2D size = first.Texture ?? second.Texture ?? third.Texture;
            int w = size.width, h = size.height;
            if ((long)w * h > 1024 * 1024)
                throw new FormatException("Bake a smaller preview (at most 1M pixels per packed map).");
            var a = new Pixels(first, w, h);
            var b = new Pixels(second, w, h);
            var c = new Pixels(third, w, h);
            var pixels = new Color32[w * h];
            for (int i = 0; i < pixels.Length; ++i)
            {
                Color32 p = a.ColorAt(i);
                switch (group)
                {
                    case "base":
                        p.a = SurfaceBytes.Alpha(p.a, b.At(i));
                        break;
                    case "normal":
                        p.g = SurfaceBytes.Green(p.g, first.Flip);
                        p.a = 255; // Unity RG or AG decoding multiplies R by A.
                        break;
                    case "height":
                        p = new Color32(a.At(i), a.At(i), a.At(i), 255);
                        break;
                    default:
                        p = new Color32(SurfaceBytes.Scale(a.At(i), s.Metallic), b.At(i), 255,
                                        SurfaceBytes.Smooth(c.At(i), s.Roughness));
                        break;
                }
                pixels[i] = p;
            }
            var t = new Texture2D(w, h, TextureFormat.RGBA32, true, group != "base");
            staged.Add(t);
            t.name = "Blendity " + group;
            t.SetPixels32(pixels);
            t.Apply(true, false);
            return t;
        }

        static void Float(Material m, string id, float value)
        {
            if (m.HasProperty(id)) m.SetFloat(id, value);
        }

        static void Bind(Material m, string id, Texture2D texture, Input s)
        {
            if (!m.HasProperty(id)) throw new FormatException("Missing Lit property " + id);
            m.SetTexture(id, texture);
            m.SetTextureScale(id, s.Scale);
            m.SetTextureOffset(id, s.Offset);
        }

        static string Configure(Material m, Input s, List<UnityEngine.Object> staged)
        {
            bool hd = s.Pipeline == "hdrp", standard = s.Pipeline == "builtin";
            bool mask = s.Alpha == "MASK", blend = s.Alpha == "BLEND";
            if (!mask && !blend && s.Alpha != "OPAQUE") throw new FormatException("Invalid alpha mode");
            SurfaceBytes.Scale(255, s.Metallic);
            SurfaceBytes.Scale(255, s.Roughness);
            SurfaceBytes.Scale(255, s.Cutoff);
            string report = s.Toon ? "Toon approximated with Lit. Assign a local toon shader. " : "";
            m.SetColor(standard ? "_Color" : "_BaseColor", s.Base.gamma);
            Bind(m, hd ? "_BaseColorMap" : standard ? "_MainTex" : "_BaseMap",
                 s.Opacity.Texture ? Pack(staged, s, "base", s.ColorMap, s.Opacity) : s.ColorMap.Texture, s);
            Float(m, "_WorkflowMode", 1);
            bool packed = s.Metal.Texture || s.Rough.Texture || s.AO.Texture;
            Float(m, "_Metallic", packed ? 1 : s.Metallic);
            Float(m, "_Smoothness", packed ? 1 : 1 - s.Roughness);
            Float(m, "_Glossiness", packed ? 1 : 1 - s.Roughness);
            Float(m, "_GlossMapScale", 1);
            if (packed)
            {
                var tex = Pack(staged, s, "mask", s.Metal, s.AO, s.Rough);
                Bind(m, hd ? "_MaskMap" : "_MetallicGlossMap", tex, s);
                m.EnableKeyword(hd ? "_MASKMAP" : standard ? "_METALLICGLOSSMAP" : "_METALLICSPECGLOSSMAP");
                if (!hd && s.AO.Texture)
                {
                    Bind(m, "_OcclusionMap", tex, s);
                    m.EnableKeyword("_OCCLUSIONMAP");
                }
            }
            if (s.Normal.Texture)
            {
                Bind(m, hd ? "_NormalMap" : "_BumpMap", Pack(staged, s, "normal", s.Normal), s);
                m.EnableKeyword("_NORMALMAP");
                if (hd) m.EnableKeyword("_NORMALMAP_TANGENT_SPACE");
            }
            if (s.Emission.maxColorComponent > 0)
            {
                m.SetColor(hd ? "_EmissiveColor" : "_EmissionColor", hd ? s.Emission : s.Emission.gamma);
                if (s.Glow.Texture) Bind(m, hd ? "_EmissiveColorMap" : "_EmissionMap", s.Glow.Texture, s);
                if (!hd || s.Glow.Texture) m.EnableKeyword(hd ? "_EMISSIVE_COLOR_MAP" : "_EMISSION");
                m.globalIlluminationFlags = MaterialGlobalIlluminationFlags.BakedEmissive;
            }
            if (s.Relief.Texture && s.Height > 0)
            {
                Bind(m, hd ? "_HeightMap" : "_ParallaxMap", Pack(staged, s, "height", s.Relief), s);
                Float(m, "_Parallax", Mathf.Min(.08f, s.Height));
                Float(m, "_HeightAmplitude", s.Height);
                Float(m, "_HeightCenter", s.Mid);
                Float(m, "_HeightPoMAmplitude", 100 * s.Height);
                Float(m, "_DisplacementMode", 2);
                m.EnableKeyword(hd ? "_PIXEL_DISPLACEMENT" : "_PARALLAXMAP");
                if (hd) m.EnableKeyword("_HEIGHTMAP");
                report += "Height uses parallax preview. Bake geometry for metric displacement. ";
            }
            Float(m, "_DoubleSidedEnable", s.DoubleSided ? 1 : 0);
            Float(m, "_Cull", s.DoubleSided ? 0 : 2);
            Float(m, "_CullMode", s.DoubleSided ? 0 : 2);
            Float(m, "_CullModeForward", s.DoubleSided ? 0 : 2);
            if (hd && s.DoubleSided) m.EnableKeyword("_DOUBLESIDED_ON");
            if (standard && s.DoubleSided) report += "Standard culls backfaces. Use a two-sided shader. ";
            Float(m, "_Cutoff", s.Cutoff);
            Float(m, "_AlphaCutoff", s.Cutoff);
            Float(m, "_AlphaCutoffEnable", mask ? 1 : 0);
            Float(m, "_AlphaClip", mask ? 1 : 0);
            Float(m, "_Mode", blend ? 2 : mask ? 1 : 0);
            Float(m, "_Surface", blend ? 1 : 0);
            Float(m, "_SurfaceType", blend ? 1 : 0);
            Float(m, "_SrcBlend", blend && !hd ? 5 : 1);
            Float(m, "_DstBlend", blend ? 10 : 0);
            Float(m, "_ZWrite", blend ? 0 : 1);
            if (mask) m.EnableKeyword("_ALPHATEST_ON");
            if (blend) m.EnableKeyword(standard ? "_ALPHABLEND_ON" : "_SURFACE_TYPE_TRANSPARENT");
            // Standard clears a redundant opaque override during editor validation.
            // Start with the native tag before either delivery path records ownership.
            string renderType = blend ? "Transparent" : mask ? "TransparentCutout" : "Opaque";
            m.SetOverrideTag("RenderType", standard && !blend && !mask ? "" : renderType);
            m.renderQueue = blend ? 3000 : mask ? 2450 : -1;
            return report;
        }
    }

    public sealed partial class LiveLinkApplier
    {
        SurfaceProfiles profiles1093 = new SurfaceProfiles();
        readonly Dictionary<int, Material> translated1093 = new Dictionary<int, Material>();
        // Remember provenance across reconnects without keeping unloaded scenes alive.
        static readonly System.Runtime.CompilerServices.ConditionalWeakTable<Material, Shader> owned1093 =
            new System.Runtime.CompilerServices.ConditionalWeakTable<Material, Shader>();
        readonly HashSet<int> explicit1093 = new HashSet<int>();
        string report1093 = "";

        partial void Offer1093(Dictionary<string, int> features)
        {
            if (Pipeline != "custom") features["materials"] = 1;
        }

        partial void Close1093()
        {
            profiles1093 = new SurfaceProfiles();
            translated1093.Clear();
            replayMaterials.Clear();
            explicit1093.Clear();
            report1093 = "";
        }

        partial void Inspect1093()
        {
            if (report1093.Length != 0)
                UnityEditor.EditorGUILayout.HelpBox(report1093, UnityEditor.MessageType.Info);
        }

        // The sender announces materials before their pixels. Keep the checked
        // binding across those temporary untextured assignments for this replay.
        static readonly System.Runtime.CompilerServices.ConditionalWeakTable<Material, string> materialTokens =
            new System.Runtime.CompilerServices.ConditionalWeakTable<Material, string>();
        readonly Dictionary<int, (Material material, MaterialStamp stamp)> replayMaterials =
            new Dictionary<int, (Material, MaterialStamp)>();

        static bool SameMap(Texture a, Texture b)
        {
            if (a == b) return true;
            return a is Texture2D left && b is Texture2D right && left.isReadable && right.isReadable &&
                left.name == right.name && left.width == right.width && left.height == right.height &&
                left.graphicsFormat == right.graphicsFormat && left.mipmapCount == right.mipmapCount &&
                left.filterMode == right.filterMode && left.wrapModeU == right.wrapModeU &&
                left.wrapModeV == right.wrapModeV && left.wrapModeW == right.wrapModeW &&
                left.anisoLevel == right.anisoLevel && left.mipMapBias.Equals(right.mipMapBias) &&
                SamePixels(left.GetRawTextureData(), right.GetRawTextureData());
        }

        static bool SameSurface(Material previous, Material next)
        {
            if (!previous || previous.shader != next.shader || previous.name != next.name) return false;
            if (previous == next) return true;
            var shader = next.shader;
            for (int i = 0; i < shader.GetPropertyCount(); ++i)
            {
                int id = shader.GetPropertyNameId(i);
                switch (shader.GetPropertyType(i))
                {
                    case UnityEngine.Rendering.ShaderPropertyType.Texture:
                        if (!previous.GetTextureScale(id).Equals(next.GetTextureScale(id)) ||
                            !previous.GetTextureOffset(id).Equals(next.GetTextureOffset(id)) ||
                            !SameMap(previous.GetTexture(id), next.GetTexture(id))) return false;
                        break;
                    case UnityEngine.Rendering.ShaderPropertyType.Color:
                    case UnityEngine.Rendering.ShaderPropertyType.Vector:
                        if (!previous.GetVector(id).Equals(next.GetVector(id))) return false;
                        break;
                    case UnityEngine.Rendering.ShaderPropertyType.Int:
                        if (previous.GetInteger(id) != next.GetInteger(id)) return false;
                        break;
                    default:
                        if (!previous.GetFloat(id).Equals(next.GetFloat(id))) return false;
                        break;
                }
            }

            // Compare serialized flags, keywords, tags and saved properties too.
            // A saved map can have a different reference from its decoded copy.
            var copy = new Material(next) { name = next.name, hideFlags = next.hideFlags };
            try
            {
                foreach (int id in next.GetTexturePropertyNameIDs())
                    if (next.GetTexture(id) != previous.GetTexture(id))
                        copy.SetTexture(id, previous.GetTexture(id));
                return UnityEditor.EditorJsonUtility.ToJson(previous) == UnityEditor.EditorJsonUtility.ToJson(copy);
            }
            finally { UnityEngine.Object.DestroyImmediate(copy); }
        }

        void RememberReplay(int key, Material existing)
        {
            // AssignMaterials has checked the paired slot, shader, saved surface
            // and map references. A domain reload loses the weak token table.
            if (scope == null || seen == null || !Bound || Pipeline == "custom" ||
                replayMaterials.ContainsKey(key) || !materialMsgs.TryGetValue(key, out var frame)) return;
            string token = frame.GetString("material126");
            if (!SyncScope.Token(token) ||
                (materialTokens.TryGetValue(existing, out string prior) && prior != token)) return;
            replayMaterials.Add(key, (existing, new MaterialStamp(existing)));
        }

        partial void Resolve1093(int key, Material existing, ref Material incoming)
        {
            if (existing && (existing != incoming || owned1093.TryGetValue(existing, out _)) &&
                (!owned1093.TryGetValue(existing, out Shader expected) || existing.shader != expected))
            {
                incoming = existing;
                report1093 = "Local material or shader retained.";
                return;
            }
            if (incoming && incoming.shader) owned1093.GetValue(incoming, material => material.shader);
            // A bound peer can send the existing material dictionary before any explicit
            // extension. Re-resolve on AssignMaterials, including late texture arrivals.
            if (Bound && Pipeline != "custom" && !explicit1093.Contains(key) &&
                materialMsgs.TryGetValue(key, out Json legacy))
            {
                if (incoming && incoming.shader && incoming.shader.name.Contains("lilToon"))
                {
                    owned1093.Remove(incoming);
                    owned1093.Add(incoming, incoming.shader);
                    translated1093.Remove(key);
                    if (scope != null && ToonMapsReady(legacy))
                        materials[key] = incoming = AdoptReplay(key, legacy.GetString("material126"), incoming);
                    return;
                }
                try { Translate1093(key, legacy); }
                catch (FormatException e) { report1093 = e.Message; }
            }
            if (translated1093.TryGetValue(key, out Material replacement)) incoming = replacement;
        }

        static string MaterialName1093(Json frame)
        {
            string name = frame.GetString("name");
            return string.IsNullOrWhiteSpace(name) ? frame.GetDict("gltf").GetString("name") : name;
        }

        // Explicit updates carry the author name inside glTF or omit it entirely.
        // Keep the resolved name on the cached frame for subsequent updates and texture replay.
        Json NamedSurface1093(int key, Json frame)
        {
            if (!string.IsNullOrWhiteSpace(frame.GetString("name"))) return frame;
            string name = frame.GetDict("gltf").GetString("name");
            if (string.IsNullOrWhiteSpace(name) && materialMsgs.TryGetValue(key, out Json source))
                name = MaterialName1093(source);
            return string.IsNullOrWhiteSpace(name) ? frame : new Json(frame) { ["name"] = name };
        }

        bool ToonMapsReady(Json frame)
        {
            var maps = frame.GetDict("maps");
            if (maps == null) return true;
            foreach (var slot in maps.Values)
                if (!(slot is Json map) || !texByKey.TryGetValue((int)map.GetNumber("texture"), out var texture) || !texture)
                    return false;
            return true;
        }

        Material AdoptReplay(int key, string token, Material next)
        {
            if (replayMaterials.TryGetValue(key, out var replay))
            {
                replayMaterials.Remove(key);
                if (replay.material && replay.stamp.Matches(replay.material) &&
                    SyncScope.Token(token) && (!materialTokens.TryGetValue(replay.material, out var prior) || prior == token) &&
                    SameSurface(replay.material, next))
                    next = replay.material;
            }
            if (SyncScope.Token(token) && !materialTokens.TryGetValue(next, out _))
                materialTokens.Add(next, token);
            return next;
        }

        bool Translate1093(int key, Json data)
        {
            var input = Read1093(data);
            input.Name = MaterialName1093(data);
            translated1093.TryGetValue(key, out Material previous);
            string token = scope != null && materialMsgs.TryGetValue(key, out var source)
                ? source.GetString("material126") : null;
            if (!profiles1093.TryGet(key, input, previous, out Material next, out report1093,
                                     paired: scope != null, token: token)) return false;
            if (scope != null)
            {
                var resolved = AdoptReplay(key, token, next);
                if (resolved != next) profiles1093.Rebind(key, resolved);
                next = resolved;
            }
            translated1093[key] = next;
            owned1093.GetValue(next, material => material.shader);
            return true;
        }

        static bool Flag1093(Json j, string name)
        {
            if (j.ContainsKey(name) && !(j[name] is bool)) throw new FormatException("Invalid " + name);
            return j.GetBool(name);
        }

        static double Number1093(Json j, string name, double fallback)
        {
            if (j == null || !j.ContainsKey(name)) return fallback;
            double value = j.GetNumber(name, double.NaN);
            if (!(Math.Abs(value) <= float.MaxValue)) throw new FormatException("Invalid " + name);
            return value;
        }

        static float Factor1093(Json j, string name, float fallback, double max = 1)
        {
            double value = Number1093(j, name, fallback);
            if (value < 0 || value > max) throw new FormatException("Out of range " + name);
            return (float)value;
        }

        static float[] Vector1093(Json j, string name, bool unit, params float[] fallback)
        {
            if (j == null || !j.ContainsKey(name)) return fallback;
            var numbers = j.GetList(name);
            if (numbers.Count != fallback.Length) throw new FormatException("Invalid " + name);
            for (int i = 0; i < numbers.Count; ++i)
            {
                if (!(numbers[i] is double n) || !(Math.Abs(n) <= float.MaxValue) || (unit && (n < 0 || n > 1)))
                    throw new FormatException("Invalid " + name);
                fallback[i] = (float)n;
            }
            return fallback;
        }

        static Json Object1093(Json j, string name)
        {
            if (j == null || !j.ContainsKey(name)) return null;
            return j.GetDict(name) ?? throw new FormatException("Invalid " + name);
        }

        SurfaceProfiles.Map Map1093(Json maps, string slot, bool srgb = false)
        {
            Json entry = Object1093(maps, slot);
            if (entry == null) return default;
            int id = SurfaceBytes.Integer(Number1093(entry, "texture", 0), 1, int.MaxValue);
            if (!texByKey.TryGetValue(id, out Texture2D t) || !t || t.isDataSRGB != srgb)
                throw new FormatException("Stage " + slot + (srgb ? " as sRGB." : " as linear data."));
            if (Number1093(entry, "uv", 0) != 0 || Number1093(entry, "radians", 0) != 0 ||
                entry.ContainsKey("scale") || entry.ContainsKey("offset"))
                throw new FormatException("Bake independent UV transforms to UV0.");
            return new SurfaceProfiles.Map {
                Texture = t, Revision = t.updateCount, Flip = Flag1093(entry, "flip_green"),
                Component = SurfaceBytes.Integer(Number1093(entry, "component", 0), 0, 3)
            };
        }

        SurfaceProfiles.Input Read1093(Json j)
        {
            Json gltf = Object1093(j, "gltf") ?? throw new FormatException("Missing glTF material");
            Json pbr = Object1093(gltf, "pbrMetallicRoughness");
            Json ext = Object1093(gltf, "extensions");
            Json maps = Object1093(j, "maps");
            Json surface = Object1093(j, "surface");
            if (surface != null && Number1093(surface, "version", 0) != 1)
                throw new FormatException("Expected surface version 1");
            Json factors = surface ?? j;
            var color = Vector1093(pbr, "baseColorFactor", true, 1, 1, 1, 1);
            var emission = Vector1093(gltf, "emissiveFactor", true, 0, 0, 0);
            float strength = Factor1093(Object1093(ext, "KHR_materials_emissive_strength"),
                                        "emissiveStrength", 1, 65504);
            var scale = Vector1093(factors, "scale", false, 1, 1);
            var offset = Vector1093(factors, "offset", false, 0, 0);
            var s = new SurfaceProfiles.Input {
                Pipeline = Pipeline, Alpha = gltf.ContainsKey("alphaMode") ? gltf.GetString("alphaMode") : "OPAQUE",
                Base = new Color(color[0], color[1], color[2], color[3] * Factor1093(factors, "opacity", 1)),
                Emission = new Color(emission[0], emission[1], emission[2]) * strength,
                Cutoff = Factor1093(gltf, "alphaCutoff", .5f), DoubleSided = Flag1093(gltf, "doubleSided"),
                Metallic = Factor1093(pbr, "metallicFactor", 1), Roughness = Factor1093(pbr, "roughnessFactor", 1),
                Toon = Object1093(ext, "BLENDITY_toon") != null,
                Height = Factor1093(factors, "height_metres", 0, float.MaxValue / 100),
                Mid = Factor1093(factors, "height_midlevel", .5f),
                Scale = new Vector2(scale[0], scale[1]), Offset = new Vector2(offset[0], offset[1]),
                ColorMap = Map1093(maps, "Base Map", true), Glow = Map1093(maps, "Emission Map", true),
                Metal = Map1093(maps, "Metallic Map"), Rough = Map1093(maps, "Roughness Map"),
                AO = Map1093(maps, "Occlusion Map"), Opacity = Map1093(maps, "Opacity Map"),
                Normal = Map1093(maps, "Normal Map"), Relief = Map1093(maps, "Height Map")
            };
            if (surface != null && surface.ContainsKey("flip_green"))
                s.Normal.Flip = Flag1093(surface, "flip_green");
            if (!s.Toon && maps != null && maps.Count > Array.FindAll(new[] { s.ColorMap, s.Glow, s.Metal, s.Rough, s.AO, s.Opacity,
                    s.Normal, s.Relief }, map => map.Texture != null).Length)
                throw new FormatException("Bake detail, seams and unsupported maps to resolved channels.");
            return s;
        }

        internal int resolvedKey1093;

        partial void Receive1093(LiveLinkMessage m, ref bool handled)
        {
            if (m.Type != "ll125_material" && m.Type != "ll125_materials") return;
            handled = true;
            resolvedKey1093 = 0;
            try
            {
                if (!Bound || m.Json.GetString("feature") != "materials" || m.Json.GetNumber("v") != 1)
                    throw new FormatException("Expected bound materials v1");
                int key = SurfaceBytes.Integer(Number1093(m.Json, "key", 0), 1, int.MaxValue);
                var frame = NamedSurface1093(key, m.Json);
                if (!Translate1093(key, frame)) return;
                materialMsgs[key] = frame;
                explicit1093.Add(key);
                resolvedKey1093 = key;
                foreach (var kv in slots)
                    if (Array.IndexOf(kv.Value, key) >= 0) AssignMaterials(kv.Key);
            }
            catch (FormatException e)
            {
                report1093 = e.Message;
            }
        }
    }
}
