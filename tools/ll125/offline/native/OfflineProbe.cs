// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.Collections;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using Blendity.LiveLink;
using UnityEngine;

public sealed class OfflineProbe : MonoBehaviour
{
    [Serializable] class Row
    {
        public string id, geometry, lighting;
        public string[] materials;
        public int[] lods;
    }

    [Serializable] class Report
    {
        public string target = "unity", nonce, group;
        public bool floor;
        public List<Row> meshes = new List<Row>();
        public List<string> lights = new List<string>(), groups = new List<string>(), events = new List<string>();
    }

    static string Env(string key) => Environment.GetEnvironmentVariable("BLENDITY_" + key);
    readonly Report report = new Report();
    Rigidbody body;
    Renderer marker;

    [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.AfterSceneLoad)]
    static void Begin()
    {
        if (!string.IsNullOrEmpty(Env("NONCE")))
            new GameObject("OfflineProbe").AddComponent<OfflineProbe>();
    }

    static Mesh MeshOf(Renderer renderer)
    {
        return renderer is SkinnedMeshRenderer skin ? skin.sharedMesh : renderer.GetComponent<MeshFilter>().sharedMesh;
    }

    void Inspect()
    {
        foreach (var link in FindObjectsByType<BlendityLink>(FindObjectsSortMode.None))
        {
            if (link.Kind != "mesh" || link.BoneOf != 0) continue;
            var lod = link.GetComponent<LODGroup>();
            var renderers = lod ? lod.GetLODs().Select(level => level.renderers.First()).ToArray()
                                : new Renderer[] { link.GetComponent<Renderer>() };
            var first = renderers[0];
            var index = first.lightmapIndex;
            string page = index >= 0 && index < LightmapSettings.lightmaps.Length
                ? LightmapSettings.lightmaps[index].lightmapColor.name : "live";
            report.meshes.Add(new Row {
                id = link.Id.ToString(), geometry = MeshOf(first).name + ":" + MeshOf(first).subMeshCount,
                lighting = page + ":" + first.lightmapScaleOffset.ToString("F5"),
                materials = first.sharedMaterials.Select(m => m.name).ToArray(),
                lods = renderers.Select(r => MeshOf(r).vertexCount).ToArray()
            });
        }
        foreach (var light in FindObjectsByType<Light>(FindObjectsSortMode.None))
            report.lights.Add(light.name + ":" + light.type + ":" + light.intensity.ToString("F4"));
    }

    void Enter(GameObject actor)
    {
        if (actor != body.gameObject) return;
        report.events.Add("enter");
        marker.enabled = true;
    }

    void Exit(GameObject actor)
    {
        if (actor != body.gameObject) return;
        report.events.Add("exit");
        marker.enabled = false;
    }

    static IEnumerator Settle()
    {
        for (int i = 0; i < 8; i++) yield return new WaitForFixedUpdate();
        yield return new WaitForEndOfFrame();
    }

    IEnumerator Start()
    {
        report.nonce = Env("NONCE");
        body = GameObject.Find("OfflineActor").GetComponent<Rigidbody>();
        marker = GameObject.Find("OfflineEffect").GetComponent<Renderer>();
        var inside = GameObject.Find("OfflineInside").transform.position;
        var outside = body.position;
        var groups = FindObjectsByType<BlendityVolumeGroup>(FindObjectsSortMode.None).Where(g => g.Active);
        report.groups.AddRange(groups.Select(g => g.GroupId));
        var group = groups.Single(g => g.GroupId == Env("GROUP"));
        report.group = group.GroupId;
        var binding = group.bindings.Single(b => b.purpose == "trigger");
        if (binding.enter.GetPersistentEventCount() != 0 || binding.exit.GetPersistentEventCount() != 0)
        {
            Application.Quit(2);
            yield break;
        }
        yield return Settle();
        if (!marker.enabled && !group.IsOccupied(body.gameObject)) report.events.Add("outside");
        body.position = inside;
        yield return Settle();
        if (!marker.enabled && group.IsOccupied(body.gameObject)) report.events.Add("unbound");
        body.position = outside;
        yield return Settle();
        if (!marker.enabled && !group.IsOccupied(body.gameObject)) report.events.Add("reset");
        binding.enter.AddListener(Enter);
        binding.exit.AddListener(Exit);
        body.position = inside;
        yield return Settle();
        if (marker.enabled && group.IsOccupied(body.gameObject)) report.events.Add("visible");
        report.floor = Physics.RaycastAll(inside, Vector3.down, 5, ~0, QueryTriggerInteraction.Ignore)
            .Any(hit => hit.rigidbody != body && hit.collider.GetComponentInParent<BlendityLink>());
        Inspect();
        var image = ScreenCapture.CaptureScreenshotAsTexture();
        File.WriteAllBytes(Env("FRAME"), image.EncodeToPNG());
        Destroy(image);
        body.position = outside;
        yield return Settle();
        if (!marker.enabled && !group.IsOccupied(body.gameObject)) report.events.Add("restored");
        File.WriteAllText(Env("OBSERVATION"), JsonUtility.ToJson(report));
        Application.Quit();
    }
}
