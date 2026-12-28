// SPDX-License-Identifier: GPL-2.0-or-later
// Copied into the disposable Unity package only. All reads run on the editor thread.
using System;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using Blendity.LiveLink;
using UnityEngine;
using Map = System.Collections.Generic.Dictionary<string, object>;

internal static class UnityReadback
{
    static GameObject control;
    static long victim;
    static int editorTicks;
    static string originalControl;

    static Map ControlState() => new Map {
        ["name"] = control.name, ["world"] = XYZ(control.transform.position),
        ["active"] = control.activeInHierarchy, ["instance"] = control.GetInstanceID()
    };

    internal static void Begin()
    {
        control = new GameObject("Local-" + Guid.NewGuid().ToString("N"));
        control.transform.position = new Vector3(17, -8, 31);
        originalControl = Digest(Json(ControlState()));
        UnityEditor.EditorApplication.update += CountTick;
    }

    static void CountTick() => ++editorTicks;

    static string Digest(string text)
    {
        using (var sha = SHA256.Create())
            return BitConverter.ToString(sha.ComputeHash(Encoding.UTF8.GetBytes(text)))
                .Replace("-", "").ToLowerInvariant();
    }

    // JsonUtility cannot represent nested arrays or an explicit null victim.
    static string Json(object value)
    {
        if (value == null) return "null";
        if (value is Map fields)
            return "{" + string.Join(",", fields.Select(p => Json(p.Key) + ":" + Json(p.Value))) + "}";
        if (value is Array array)
            return "[" + string.Join(",", array.Cast<object>().Select(Json)) + "]";
        if (value is float || value is int) value = Convert.ToDouble(value);
        return VolumeWire.Json(value);
    }

    static float[] XYZ(Vector3 v) => new[] { v.x, v.y, v.z };
    static string Id(long id) => id.ToString(CultureInfo.InvariantCulture);

    static void ReadGroup(string root, Map data)
    {
        // This file provides only the lookup key. Never read an expected state.
        var source = (Map)MiniJson.Parse(File.ReadAllText(Path.Combine(root, "source1.json")));
        var key = source.GetDict("measurements").GetString("group_id");
        var matches = Resources.FindObjectsOfTypeAll<BlendityVolumeGroup>()
            .Where(g => g && g.gameObject.scene.isLoaded && g.GroupId == key).ToArray();
        if (matches.Length != 1 || string.IsNullOrEmpty(key)) return;
        data["group_id"] = matches[0].GroupId;
        data["enabled"] = matches[0].Active;
    }

    static void ReadVictim(GameObject[] objects, BlendityLink[] links, Map data)
    {
        var named = objects.Where(o => o.name == "LL1130Delete").ToArray();
        if (named.Length == 0)
        {
            // Require prior positive identification and check inactive and renamed links.
            if (victim > 0 && !links.Any(l => l.Id == victim)) data["victim_id"] = null;
            return;
        }
        if (named.Length != 1) return;
        var link = named[0].GetComponent<BlendityLink>();
        if (!link || link.Id <= 0 || links.Count(l => l.Id == link.Id) != 1) return;
        if (victim == 0) victim = link.Id;
        if (victim == link.Id) data["victim_id"] = Id(link.Id);
    }

    static void ReadBox(GameObject box, BlendityLink[] links, Map data, Map native)
    {
        var link = box.GetComponent<BlendityLink>();
        var mesh = box.GetComponent<MeshFilter>()?.sharedMesh;
        if (!link || link.Id <= 0 || links.Count(l => l.Id == link.Id) != 1 || !mesh) return;
        data["box_id"] = Id(link.Id);
        native["world"] = XYZ(box.transform.position);
        data["x"] = Mathf.Abs(box.transform.position.x);
        var mat = box.GetComponent<Renderer>()?.sharedMaterial;
        if (mat)
        {
            var property = mat.HasProperty("_BaseColor") ? "_BaseColor" : "_Color";
            if (mat.HasProperty(property))
            {
                var color = mat.GetColor(property);
                native["property"] = property;
                native["gamma"] = new[] { color.r, color.g, color.b };
                // Inverse of LiveLinkApplier.OnMaterial's Color.gamma.
                var linear = color.linear;
                data["rgb"] = new[] { linear.r, linear.g, linear.b };
            }
        }
        native["readable"] = mesh.isReadable;
        if (!mesh.isReadable) return;
        data["positions"] = mesh.vertices.Select(XYZ).ToArray();
        native["triangles"] = mesh.triangles;
        var uv = mesh.uv2;
        if (uv.Length == mesh.vertexCount ||
            (uv.Length == 0 && !mesh.HasVertexAttribute(UnityEngine.Rendering.VertexAttribute.TexCoord1)))
            data["uv2"] = uv.Select(v => new[] { v.x, v.y }).ToArray();
    }

    internal static void Write(string root, int index, string original, LiveLinkApplier app)
    {
        var data = new Map();
        var native = new Map();
        var extra = new Map {
            ["measurements"] = data, ["native"] = native,
            ["binding"] = app.Scene, ["peer"] = app.Peer, ["profile"] = app.Pipeline,
            ["project"] = Application.dataPath, ["seq"] = editorTicks,
            ["messages"] = LiveLinkClient.Messages, ["connected"] = LiveLinkClient.Connected,
            ["hardware"] = SystemInfo.processorType + " / " + SystemInfo.graphicsDeviceName
        };
        var package = UnityEditor.PackageManager.PackageInfo.FindForAssembly(typeof(LiveLinkClient).Assembly);
        if (package != null) extra["bridgeVersion"] = package.version;
        if (control && control.scene.isLoaded)
        {
            native["control"] = ControlState();
            native["before"] = originalControl;
            var current = Digest(Json(native["control"]));
            native["current"] = current;
            if (current == originalControl && LiveLinkClient.Connected && app.Bound)
                extra["local"] = current;
        }
        var objects = Resources.FindObjectsOfTypeAll<GameObject>()
            .Where(o => o && o.scene.isLoaded).ToArray();
        var links = objects.Select(o => o.GetComponent<BlendityLink>()).Where(l => l).ToArray();
        ReadVictim(objects, links, data);
        try
        {
            var box = objects.Single(o => o.name == "LL1130Box");
            ReadBox(box, links, data, native);
            var lamp = objects.Single(o => o.name == "LL1130Light").GetComponentInChildren<Light>();
            var camera = objects.Single(o => o.name == "LL1130Camera").GetComponentInChildren<Camera>();
            if (lamp)
            {
                native["lightType"] = lamp.type.ToString();
                native["lightIntensity"] = lamp.intensity;
                // LL1130 uses point lights in assumed candela, unchanged by Photometry.
                if (lamp.type == LightType.Point && lamp.isActiveAndEnabled)
                    data["intensity"] = lamp.intensity;
            }
            if (camera && !camera.orthographic) data["fov"] = camera.fieldOfView;
            ReadGroup(root, data);
        }
        catch (Exception error)
        {
            native["error"] = error.Message;
        }
        var path = Path.Combine(root, "unity" + index + ".json");
        var text = original.Substring(0, original.Length - 1) + "," + Json(extra).Substring(1);
        File.WriteAllText(path + ".tmp", text);
        File.Move(path + ".tmp", path);
    }
}
