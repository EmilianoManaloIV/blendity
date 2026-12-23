// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.Collections;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using Blendity.LiveLink;
using UnityEngine;

public sealed class LobbyProbe : MonoBehaviour
{
    public BlendityVolumeGroup group;
    public AudioSource channel;
    public Rigidbody actor;
    int tick;
    readonly List<string> events = new List<string>(), actions = new List<string>(), weights = new List<string>();

    public void Enter(GameObject target) => Record(target, "Enter");
    public void Exit(GameObject target) => Record(target, "Exit");

    void Record(GameObject target, string kind)
    {
        string row = $"[{tick},\"{target.name}\",\"{group.GroupId}\",\"{kind}\"";
        events.Add(row + "]");
        actions.Add(row + $",\"{group.bindings[0].key}\"]");
    }

    [Serializable] sealed class Snapshot { public BlendityVolumeEffect[] effects; }

    public void Report()
    {
        if (!group.Active || !group.persisted || group.Triggers.Length != 2)
            throw new InvalidDataException("Missing baked lobby");
        if (group.GetBindingStatus("42") != BlendityVolumeStatus.Ready ||
            group.GetBindingStatus("43") != BlendityVolumeStatus.Unbound ||
            group.GetBindingStatus("44") != BlendityVolumeStatus.Ready)
            throw new InvalidDataException("Unexpected local binding state");
        var effects = JsonUtility.FromJson<Snapshot>(JsonUtility.ToJson(group)).effects;
        var profiles = effects.Select(e => $"[\"{e.id}\",\"{e.purpose}\",{e.version},\"{e.key}\"]");
        var keys = group.bindings.Where(b => b.purpose == "trigger").Select(b => "\"" + b.key + "\"");
        File.WriteAllText(Environment.GetEnvironmentVariable("VG_RESULT"),
            $"{{\"group\":\"{group.GroupId}\",\"profiles\":[{string.Join(",", profiles)}]," +
            $"\"handlers\":[{string.Join(",", keys)}],\"actions\":[{string.Join(",", actions)}]," +
            $"\"events\":[{string.Join(",", events)}],\"weights\":[[\"{actor.name}\",\"{group.GroupId}\",[{string.Join(",", weights)}]]]}}");
    }

    IEnumerator Start()
    {
        foreach (float x in new float[] {-1, .5f, 2, 3.75f, 4, 4.25f, 7.5f, 9})
        {
            actor.position = new Vector3(x, 2, 2);
            for (int i = 0; i < 4; ++i) yield return new WaitForFixedUpdate();
            // Let LateUpdate apply audio before sampling, including in batch mode.
            yield return null;
            yield return null;
            if (group.IsOccupied(actor.gameObject) != (tick > 0 && tick < 7))
                throw new InvalidDataException("Unexpected actor occupancy at tick " + tick);
            weights.Add(channel.volume.ToString("R", CultureInfo.InvariantCulture));
            ++tick;
        }
        Report();
        Application.Quit();
    }
}
