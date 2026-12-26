# SPDX-License-Identifier: GPL-2.0-or-later
"""The Unity bridge's replay test (Tests/Editor/ReplayTests.cs) in two scratch projects, built-in and URP (rounds 376-381).

    py run_replay_tests.py <Unity.exe> <a work folder> [<a project's Packages/manifest.json to take its packages from>]

The built-in project is an avatar project - stand-ins of VRChat's avatar SDK types (VrcStandIns/Avatar: their documented
full names and fields) - and checks the Avatar Descriptor and PhysBone the bridge sets; the URP project is a world
project (VrcStandIns/World) and checks its one Scene Descriptor, and that nothing of an avatar's is set. Each project's results go to <work>/<project>_results.xml and its log to <work>/<project>_test.log."""
import json
import os
import shutil
import subprocess
import sys
import xml.etree.ElementTree as ET

HERE = os.path.dirname(os.path.abspath(__file__))
PACKAGE = os.path.join(HERE, "com.blendity.livelink").replace("\\", "/")


def replay_passed(path):
    try:
        root = ET.parse(path).getroot()
    except (ET.ParseError, OSError):
        return False
    cases = list(root.iter("test-case"))
    required = {"RecordedSessionLeavesTheScene",
                "CompoundDoorwayReplaysAndRetiresOnlyOwnedCollision",
                "UnityNamedPartImportsAsInvisibleConvexMesh",
                "ColliderSetReplacesOneOwnerAndPreservesManualChildrenAcrossReplay",
                "ColliderChoicesRetireDisabledRolesAndStayOffOnReconnect",
                "ColliderSetBindsPhysicsAssetTriggerAndLayerOverrides",
                "ParentScaleRetiresUnsupportedCompoundAndKeepsSequence",
                "ColliderSetRejectsMalformedReplacementWithoutInstallingItsValidPrefix",
                "VertexEditsStayLiveAndSaveTogetherWithColliderAndSubmeshes",
                "SameNamesAndRemotePathsKeepSeparateAssetsAndLeaveReplacedMeshesAlone"}
    return (root.get("result") == "Passed" and required <= {c.get("name") for c in cases}
            and all(c.get("result") == "Passed" for c in cases))


def run(unity, work, base_manifest):
    base = json.load(open(base_manifest))["dependencies"] if base_manifest else {}
    base.pop("com.blendity.livelink", None)
    results = {}
    for name, urp in (("u376b", False), ("u376u", True)):
        proj = os.path.join(work, name)
        marker = os.path.join(proj, ".blendity-smoke-project")
        if os.path.exists(proj) and not os.path.isfile(marker):
            raise SystemExit("Use a fresh scratch directory for replay tests: " + proj)
        if not os.path.isdir(os.path.join(proj, "ProjectSettings")):
            subprocess.run([unity, "-batchmode", "-nographics", "-createProject", proj, "-quit", "-logFile", os.path.join(work, name + "_create.log")], check=True)
            with open(marker, "a"):
                pass
        stubs = os.path.join(proj, "Assets", "VrcStubs")
        shutil.rmtree(stubs, ignore_errors=True)
        if os.path.exists(stubs + ".meta"):
            os.remove(stubs + ".meta")
        shutil.copytree(os.path.join(HERE, "VrcStandIns", "World" if urp else "Avatar"), stubs)
        deps = dict(base)
        deps["com.blendity.livelink"] = "file:" + PACKAGE
        with open(os.path.join(proj, "ProjectSettings", "ProjectVersion.txt"), encoding="utf-8-sig") as version:
            unity_2022 = version.readline().startswith("m_EditorVersion: 2022.3.")
        deps["com.unity.test-framework"] = "1.1.33" if unity_2022 else "1.8.0"
        if urp:
            deps["com.unity.render-pipelines.universal"] = "14.0.10" if unity_2022 else "17.6.0"
        os.makedirs(os.path.join(proj, "Packages"), exist_ok=True)
        json.dump({"dependencies": deps, "testables": ["com.blendity.livelink"]}, open(os.path.join(proj, "Packages", "manifest.json"), "w"), indent=2)
        out = os.path.join(work, name + "_results.xml")
        if os.path.exists(out):
            os.remove(out)
        if urp:
            # Installing Universal RP alone leaves a fresh project on Built-in.
            subprocess.run([unity, "-batchmode", "-nographics", "-projectPath", proj,
                            "-executeMethod", "Blendity.Replay.ConfigureUrp.Run", "-quit",
                            "-logFile", os.path.join(work, name + "_pipeline.log")], check=True)
        r = subprocess.run([unity, "-batchmode", "-nographics", "-projectPath", proj, "-runTests", "-testPlatform", "EditMode",
                            "-testFilter", "Blendity.LiveLink.Tests.ReplayTests", "-testResults", out, "-logFile", os.path.join(work, name + "_test.log")], check=False)
        text = open(out, encoding="utf-8").read() if os.path.exists(out) else ""
        i = text.find("<test-run")
        results[name] = (r.returncode or int(not replay_passed(out)), text[i:i + 400] if i >= 0 else "no results")
    for k, v in results.items():
        print(k, "exit", v[0], v[1])
    return int(any(v[0] for v in results.values()))


if __name__ == "__main__":
    if len(sys.argv) < 3:
        raise SystemExit(__doc__)
    sys.exit(run(sys.argv[1], sys.argv[2], sys.argv[3] if len(sys.argv) > 3 else None))
