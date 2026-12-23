// SPDX-License-Identifier: GPL-2.0-or-later
// Copy to Assets/Editor in a disposable scene with a baked, noncoplanar LightProbeGroup.
// Run -executeMethod ProbePath1094.Run. Requires at least two distinct X coordinates.
using System;
using System.Collections.Generic;
using System.Reflection;
using Blendity.LiveLink;
using UnityEngine;
using UnityEngine.Rendering;

public static class ProbePath1094
{
    public static void Run()
    {
        var before = LightmapSettings.lightProbes;
        if (!before || before.count < 5) throw new Exception("Bake at least five probes first");
        var applier = new LiveLinkApplier();
        var points = before.positions;
        Array.Sort(points, (a, b) => a.x.CompareTo(b.x));
        Vector3 left = points[0], right = points[points.Length - 1];
        if (right.x <= left.x) throw new Exception("Need distinct X cells");
        var data = new List<object>();
        foreach (Vector3 point in points)
        {
            data.Add((double)point.x);
            data.Add((double)point.y);
            data.Add((double)point.z);
            for (int k = 0; k < 27; k++)
                data.Add(k == 0 ? (point.x - left.x) / (right.x - left.x) / 0.282095 : k == 9 ? 1.0 : 0.0);
        }
        var capture = new Dictionary<string, object> {
            {"format","sh9_rgb"}, {"source","blendity"}, {"count",(double)points.Length},
            {"revision","12"}, {"data",data}, {"includes_sky",false}
        };
        var body = new Dictionary<string, object> {{"revision","12"},{"capture",capture}};
        var decode = typeof(LiveLinkApplier).GetMethod("DecodeSH", BindingFlags.NonPublic | BindingFlags.Static);
        object[] args = {body, null, null};
        decode.Invoke(null, args);
        var positions = (Vector3[])args[1];
        var values = (SphericalHarmonicsL2[])args[2];
        if (positions[0] != left || values[0][0, 3] != 0.488603f) throw new Exception("World X flipped");
        var actor = new GameObject("Moving receiver", typeof(MeshRenderer));
        try
        {
            if (!applier.TryPreviewProbes(positions, values, out string reason)) throw new Exception(reason);
            var installed = LightmapSettings.lightProbes;
            var renderer = actor.GetComponent<MeshRenderer>();
            for (int i = 0; i <= 10; i++)
            {
                actor.transform.position = Vector3.Lerp(left, right, i / 10f);
                LightProbes.GetInterpolatedProbe(actor.transform.position, renderer, out var sh);
                if (Mathf.Abs(sh[0, 0] - i / 10f) > 0.02f) throw new Exception("Wrong cell " + i);
            }
            var duplicate = (Vector3[])positions.Clone();
            duplicate[0] = duplicate[1];
            if (applier.TryPreviewProbes(duplicate, values, out reason) || installed != LightmapSettings.lightProbes)
                throw new Exception("Mismatched topology replaced preview");
            values[0][1, 8] = float.NaN;
            if (applier.TryPreviewProbes(positions, values, out reason) || installed != LightmapSettings.lightProbes)
                throw new Exception("Invalid sample replaced preview");
            applier.Apply(new LiveLinkMessage {Json = new Dictionary<string, object>{{"t","sync"}}});
            if (LightmapSettings.lightProbes != before) throw new Exception("Sync lost original probes");
        }
        finally
        {
            applier.EndProbePreview();
            UnityEngine.Object.DestroyImmediate(actor);
        }
        Debug.Log("1094 movement, rejection and restoration passed");
    }
}
