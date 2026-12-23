// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.IO;
using System.Linq;
using Blendity.LiveLink;
using UnityEngine;
using UnityEditor;
using UnityEditor.Build.Reporting;
using UnityEditor.Events;
using UnityEditor.SceneManagement;

public static class LobbyBuild
{
    public static void Bake()
    {
        const string path = "Assets/PackagedLobby.unity";
        if (File.Exists(path)) throw new IOException("Use a fresh scratch project");
        var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
        var stream = new LiveLinkStream();
        var bytes = File.ReadAllBytes(Environment.GetEnvironmentVariable("VG_STREAM"));
        stream.Feed(bytes, bytes.Length);
        var link = new LiveLinkApplier();
        link.Apply(stream.Next());
        link.Apply(stream.Next());
        var probe = new GameObject("200").AddComponent<LobbyProbe>();
        probe.transform.position = new Vector3(-1, 2, 2);
        probe.actor = probe.gameObject.AddComponent<Rigidbody>();
        probe.actor.isKinematic = true;
        probe.gameObject.AddComponent<SphereCollider>().radius = .01f;
        probe.channel = probe.gameObject.AddComponent<AudioSource>();
        probe.channel.volume = 0;
        var group = probe.group = UnityEngine.Object.FindObjectsByType<BlendityVolumeGroup>(
            FindObjectsSortMode.None).Single();
        group.listener = probe.gameObject.AddComponent<AudioListener>();
        var binding = new BlendityVolumeBinding { key = "lobby.bound" };
        UnityEventTools.AddPersistentListener<GameObject>(binding.enter, probe.Enter);
        UnityEventTools.AddPersistentListener<GameObject>(binding.exit, probe.Exit);
        group.bindings = new[] { binding, new BlendityVolumeBinding {
            purpose = "audio", key = "lobby.audio", audioSource = probe.channel, value = 1 } };
        link.Apply(stream.Next());
        link.PersistVolumeGroups();
        probe.Report();
        if (!EditorSceneManager.SaveScene(scene, path)) throw new IOException(path);
        var report = BuildPipeline.BuildPlayer(new[] {path}, Environment.GetEnvironmentVariable("VG_ARTIFACT"),
            BuildTarget.StandaloneWindows64, BuildOptions.None);
        if (report.summary.result != BuildResult.Succeeded) throw new IOException("Player build failed");
    }
}
