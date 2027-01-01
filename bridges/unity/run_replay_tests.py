# SPDX-License-Identifier: GPL-2.0-or-later
"""The Unity bridge's replay test (Tests/Editor/ReplayTests.cs) in three scratch projects, built-in and URP (rounds 376-381).

    py run_replay_tests.py <Unity.exe> <a work folder> [<a project's Packages/manifest.json to take its packages from>]

The first project has no SDK. The second is an avatar project - stand-ins of VRChat's avatar SDK types (VrcStandIns/Avatar: their documented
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


# Pin the replay inventory independently of Unity discovery. A filtered or
# partially discovered fixture can still have internally consistent totals.
FIXTURE = "Blendity.LiveLink.Tests.ReplayTests."
REQUIRED_CASES = {
    'BlockoutReconnectRecoversBlankLegacySurfaceOnlyAfterTextureArrives("instancing")',
    'BlockoutReconnectRecoversBlankLegacySurfaceOnlyAfterTextureArrives("queue")',
    'BlockoutReconnectRecoversBlankLegacySurfaceOnlyAfterTextureArrives("tint")',
    'BlockoutTexturesKeepSlotTransformsAndLocalReplacements',
    'BlockoutTriggerHelperRemainsInvisibleAfterRemovalAndResync',
    'BulkAssetsKeepLocallyAssignedTexture',
    'BulkAssetsRejectIncompleteAndSupersededRevisionsAndPreserveNativeSlots',
    'BulkAssetsReplaceUntouchedMaterialOnBothSlots',
    'BulkAtlasChecksPlacementAndCornersBeforeApplicationAndSupportsDeltaAndUndo',
    'CapturedEnvironmentReceiptsReflectNativeApplication',
    'ColliderChoicesRetireDisabledRolesAndStayOffOnReconnect',
    'ColliderSetBindsPhysicsAssetTriggerAndLayerOverrides',
    'ColliderSetDefaultMaskUsesProjectRulesWithoutOverridingThem',
    'ColliderSetGroupsLegacyAndCurrentPartsWithoutClaimingManualChildren',
    'ColliderSetPackedBoxesPreserveManualComponentsAndFallbackForDistinctTransforms',
    'ColliderSetRejectsMalformedReplacementWithoutInstallingItsValidPrefix',
    'ColliderSetReplacesOneOwnerAndPreservesManualChildrenAcrossReplay',
    'ColliderSetRetiresMovedPartsAndPreservesManualContents',
    'CompleteAtlasClearRejectsCorruptionAndReplaysOnce',
    'CompoundDoorwayReplaysAndRetiresOnlyOwnedCollision',
    'CopiedLinksCannotCompeteForAnIdOrMeshOnReconnect',
    'EnvironmentEditsValidateBeforeWritingAndRestoreTheLocalLook',
    'GroupPreservesWorldPositionsAndRejectsStaleOrMalformedReplacements',
    'GroupPreviewUsesWindowedRgbAndHonorsTransferPolicy',
    'ImportedColorPagePreservesLocalDirectionalLighting',
    'ImportedGroupCannotReplaceAnEditedOrSubstitutedUnityGroup',
    'LargeCompoundReplacesEveryPartAndRetiresAsOneSet',
    'LegacySyncChecksAllOwnersBeforePruningAnySibling',
    'OrdinaryReconnectPreservesNativeChartUntilGeometryChanges(False)',
    'OrdinaryReconnectPreservesNativeChartUntilGeometryChanges(True)',
    'PairedDestinationRemovalRequiresLocalDecisionUnlessAutomatic("automatic")',
    'PairedDestinationRemovalRequiresLocalDecisionUnlessAutomatic("protect")',
    'PairedDestinationRemovalRequiresLocalDecisionUnlessAutomatic("two_way")',
    'PairedPreviewKeepsNativeMeshUntilExactAndProtectsOmittedOwners',
    'ParentScaleRetiresUnsupportedCompoundAndKeepsSequence',
    'PartialSyncAndInvalidDeletesKeepTheLastColliderAndItsOwner',
    'PendingLightmapKeepsInstalledHdrPageUntilItsMatchingMeshArrives',
    'RebindAfterInterruptedImportKeepsMeshComponentsAndLocalMaterials',
    'ReconnectPreservesBothUvChannelsMeshColliderAndLocalComponents',
    'RecordedSessionLeavesTheScene',
    'ExplicitRequestsPreserveManualSdkComponentsOnTheSameObject',
    'SavedPrefabReferencesKeepPlacementAndExcludeLinkedChildren',
    'ReloadKeepsAtlasAlignedWithBothUvChannels',
    'ManagedMeshesKeepIdentityAndOnlyUpdateExplicitFollowers',
    'RenderedMeshUsesNewLightmapChannelAfterInPlaceUpdate',
    'ReopenedProbeGroupAcceptsUpdatesOnlyWhenStillUnedited(False)',
    'ReopenedProbeGroupAcceptsUpdatesOnlyWhenStillUnedited(True)',
    'SameNamesAndRemotePathsKeepSeparateAssetsAndLeaveReplacedMeshesAlone',
    'UnavailableVolumePackageLeavesTheObjectAlone',
    'UnityNamedPartImportsAsInvisibleConvexMesh',
    'VertexEditsStayLiveAndSaveTogetherWithColliderAndSubmeshes',
    'VolumeMissingComponentsLeaveNoOrphanOnReset',
    'VolumePersistReopenRefreshAndRetirePreservesLocalBindings',
    'VolumeSourceMustMatchAndAllSkipsSolids',
    'VolumeTransactionsRejectDuplicatesMissingSourceAndStaleSets',
}
HEADLESS_SKIPS = {
    "CapturedEnvironmentReceiptsReflectNativeApplication":
        "Supply extracted driver captures from environments.py.",
    "RenderedMeshUsesNewLightmapChannelAfterInPlaceUpdate":
        "Requires a graphics device and the built-in Standard shader.",
}


def replay_passed(path, *, headless=False):
    """Require a full pass by default, including for run_sdk_tests.py."""
    try:
        root = ET.parse(path).getroot()
    except (ET.ParseError, OSError, LookupError, ValueError):
        return False
    if root.tag != "test-run" or root.find(".//failure") is not None:
        return False
    for suite in root.iter("test-suite"):
        if suite.get("result") != "Passed" and not (
                headless and root.get("result") == "Skipped:Ignored"
                and suite.get("result") == "Skipped" and suite.get("label") == "Ignored"):
            return False

    seen = set()
    skipped = {}
    for case in root.iter("test-case"):
        name = case.get("name")
        if not name or name in seen or case.get("fullname") != FIXTURE + name:
            return False
        seen.add(name)
        if case.get("result") == "Passed":
            continue
        reason = case.findtext("reason/message")
        if not (headless and case.get("result") == "Skipped" and case.get("label") == "Ignored"
                and name in HEADLESS_SKIPS and reason == HEADLESS_SKIPS[name]):
            return False
        skipped[name] = reason

    counts = {"total": len(seen), "passed": len(seen) - len(skipped),
              "skipped": len(skipped), "failed": 0, "inconclusive": 0}
    if "testcasecount" in root.attrib:
        counts["testcasecount"] = len(seen)
    if not REQUIRED_CASES <= seen or any(root.get(k) != str(v) for k, v in counts.items()):
        return False
    if root.get("result") != ("Skipped:Ignored" if skipped else "Passed"):
        return False
    for name, reason in skipped.items():
        print(os.path.basename(path), "headless skip", name, reason)
    return True


def run(unity, work, base_manifest):
    base = json.load(open(base_manifest))["dependencies"] if base_manifest else {}
    base.pop("com.blendity.livelink", None)
    results = {}
    for name, urp in (("u1490plain", False), ("u376b", False), ("u376u", True)):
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
        if name != "u1490plain":
            shutil.copytree(os.path.join(HERE, "VrcStandIns", "World" if urp else "Avatar"), stubs)
        deps = {} if name == "u1490plain" else dict(base)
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
        sdk = "none" if name == "u1490plain" else "world" if urp else "avatar"
        r = subprocess.run([unity, "-blendityReplaySdk", sdk, "-batchmode", "-nographics", "-projectPath", proj, "-runTests", "-testPlatform", "EditMode",
                            "-testFilter", "Blendity.LiveLink.Tests.ReplayTests", "-testResults", out, "-logFile", os.path.join(work, name + "_test.log")], check=False)
        text = open(out, encoding="utf-8").read() if os.path.exists(out) else ""
        i = text.find("<test-run")
        results[name] = (r.returncode or int(not replay_passed(out, headless=True)), text[i:i + 400] if i >= 0 else "no results")
    for k, v in results.items():
        print(k, "exit", v[0], v[1])
    return int(any(v[0] for v in results.values()))


if __name__ == "__main__":
    if len(sys.argv) < 3:
        raise SystemExit(__doc__)
    sys.exit(run(sys.argv[1], sys.argv[2], sys.argv[3] if len(sys.argv) > 3 else None))
