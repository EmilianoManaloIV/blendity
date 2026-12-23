// SPDX-License-Identifier: GPL-2.0-or-later
// Copy to Assets/Editor in an empty disposable project and run -executeMethod LightPath1094.Run.
using System;
using System.Collections.Generic;
using System.Reflection;
using Blendity.LiveLink;
using UnityEngine;

public static class LightPath1094
{
    public static void Run()
    {
        var applier = new LiveLinkApplier();
        typeof(LiveLinkApplier).GetMethod("Hello", BindingFlags.NonPublic | BindingFlags.Instance).Invoke(applier, null);
        applier.Apply(new LiveLinkMessage {Json = new Dictionary<string, object>{{"t","object"},{"id",42d},{"kind","light"}}});
        var go = applier.Objects[42];
        try
        {

            go.transform.position = new Vector3(1, 2, 3);
            var lamp = go.GetComponent<Light>();
            var envelope = new Dictionary<string, object> {
                {"t","ll125"}, {"v",1d}, {"peer",applier.Peer}, {"scene","room"}, {"session","s1"}, {"ready",true}
            };
            applier.Apply(new LiveLinkMessage {Json = envelope});
            var legacy = new Dictionary<string, object> {{"t","light"},{"id",42d},{"type","area"}};
            applier.Apply(new LiveLinkMessage {Json = legacy});
            if (lamp.lightmapBakeType != LightmapBakeType.Baked || !applier.LightingNotice.Contains("bake"))
                throw new Exception("No area bake warning");
            var spot = new Dictionary<string, object> {
                {"ordinal",0d},{"position",new List<object>{1d,2d,3d}},{"forward",new List<object>{0d,0d,1d}},
                {"up",new List<object>{0d,1d,0d}},{"kind",2d},{"unit",2d},{"assumed_unit",0d},
                {"intensity",100d},{"color",new List<object>{1d,1d,1d}},{"kelvin",0d},{"range_m",10d},
                {"inner_deg",20d},{"outer_deg",40d},{"width_m",1d},{"height_m",1d},{"mode",0d},
                {"shadows",2d},{"shadow_strength",0.5d},{"shadow_radius_m",0d},{"shadow_angle_deg",0d}
            };
            envelope["t"] = "ll125_lights";
            envelope["feature"] = "lights";
            envelope["owner"] = "42";
            envelope["revision"] = "1";
            var lights = new List<object>{spot};
            envelope["body"] = new Dictionary<string, object>{{"type","lights"},{"lights",lights}};
            applier.Apply(new LiveLinkMessage {Json = envelope});
            if (lamp.type != LightType.Spot || lamp.intensity != 100 || lamp.shadowStrength != 0.5f ||
                lamp.shadows != LightShadows.Soft || go.GetComponentsInChildren<Light>().Length != 1)
                throw new Exception("Spot conversion failed " + applier.LightingNotice);
            var bad = new Dictionary<string, object>(spot) { ["ordinal"] = 1d, ["unit"] = 4d };
            spot["intensity"] = 50d;
            lights.Add(bad);
            envelope["revision"] = "2";
            applier.Apply(new LiveLinkMessage {Json = envelope});
            if (lamp.intensity != 100 || go.transform.childCount != 0) throw new Exception("Partial replacement");
            lights.RemoveAt(1);
            lights.Clear();
            applier.Apply(new LiveLinkMessage {Json = envelope});
            if (lamp.enabled) throw new Exception("Stale primary");
            lights.Add(spot);
            envelope["revision"] = "3";
            applier.Apply(new LiveLinkMessage {Json = envelope});
            if (!lamp.enabled || lamp.intensity != 50) throw new Exception("Reactivation failed");
            lamp.intensity = 7;
            envelope["revision"] = "4";
            applier.Apply(new LiveLinkMessage {Json = envelope});
            var reflection = new Dictionary<string, object> {{"t","reflectionprobe"},{"id",42d},{"intensity",2d}};
            applier.Apply(new LiveLinkMessage {Json = reflection});
            var reconnect = new LiveLinkApplier();
            reconnect.Apply(new LiveLinkMessage {Json = legacy});
            reflection["intensity"] = 3d;
            reconnect.Apply(new LiveLinkMessage {Json = reflection});
            if (go.GetComponent<ReflectionProbe>().intensity != 3) throw new Exception("Lost reflection ownership");
            envelope["revision"] = "5";
            envelope["body"] = new Dictionary<string, object> {
                {"type","probe"},{"kind",1d},{"owner","42"},{"revision","5"},{"retire",true}
            };
            applier.Apply(new LiveLinkMessage {Json = envelope});
            if (go.GetComponent<ReflectionProbe>() != null) throw new Exception("Stale reflection probe");
            var local = go.AddComponent<ReflectionProbe>();
            envelope["revision"] = "6";
            ((Dictionary<string, object>)envelope["body"])["revision"] = "6";
            applier.Apply(new LiveLinkMessage {Json = envelope});
            if (!local) throw new Exception("Removed local reflection probe");
            if (lamp.intensity != 7) throw new Exception("Local override lost");
            Debug.Log("1094 area warning, spot, atomic rejection and local override passed");
        }
        finally { UnityEngine.Object.DestroyImmediate(go); }
    }
}
