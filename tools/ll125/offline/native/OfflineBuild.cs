// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.IO;
using UnityEditor;
using UnityEditor.Build.Reporting;
using UnityEngine;

public static class OfflineBuild
{
    public static void Build()
    {
        var path = Path.GetFullPath(Environment.GetEnvironmentVariable("BLENDITY_FIXTURE")).Replace((char)92, '/');
        if (!path.StartsWith(Application.dataPath + "/", StringComparison.OrdinalIgnoreCase))
            throw new ArgumentException("Expected scene in project Assets");
        var result = BuildPipeline.BuildPlayer(new BuildPlayerOptions {
            scenes = new[] { "Assets" + path.Substring(Application.dataPath.Length) },
            locationPathName = Path.Combine(Environment.GetEnvironmentVariable("BLENDITY_PACKAGE"), "Offline.exe"),
            target = BuildTarget.StandaloneWindows64,
            options = BuildOptions.StrictMode
        });
        if (result.summary.result != BuildResult.Succeeded) throw new Exception("Offline player build failed");
    }
}
