# 1503: Qualify Unity

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task A5 for local implementation
- **Requirements:** Q-03
- **Decisions:** none needed
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Qualify Unity as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for A5 is the behavior below. Dependencies include L8, L7, R5, R7, I8.
- Exclude publication, deployment and unrelated changes.

## Likely files
- Under bridges/unity own qualify_unity.py, test_qualify_unity.py, QualificationCheck/RoomPrefabTests.cs, package Editor/NativeReferences.cs,
  Editor/LiveLinkProject.cs, Tests/Editor/ProjectSyncTests.cs, Tests/Editor/UnityQualificationTests.cs and matching metadata.
  Leave A1 geometry, R8 component handling and L8 interrupted replay to their producers.
  Hub owns joined registration, peer transport, history decisions and export settings.

## Acceptance criteria
1. Run the common bridge suite in a disposable project and a copy of Sample Residence. Verify UV alignment, lightmap reload, prefabs and zero automatic VRChat additions.
2. Preserve existing project data and unaffected behavior. Refuse overlapping scratch roots and stale results.
3. Capture saved native reference placements using R1/R2/R3 identity, geometry and filters.
   Reject generated descendants and signal partial coverage on failed reads for R6/R7.
4. Exercise resolved image dimensions and recovery through existing paired routes. Preserve manual
   bindings and keep unsupported import and atomic bake capabilities disabled per ADR 0211.

## Tests and checks to run
Exercise the acceptance case and a failure path in scratch. Run affected groups and relevant stress sections under hub coordination.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1503-a5-qualify-unity.md

## Outcome
Local candidate on 5e67f8624, in review. LiveLinkProject.RouteProject and NativeReferences.cs
answer R4 referencePoll127 for the current saved paired scene with immutable partial UTF-8
geometry. LiveLinkStream applies strict framing. LiveLinkClient disconnect clears the cached
transfer. There is no deletion authority from omission. CheckExportedMap validates PNG size
before decoding. Transient Texture2D and native lightmap assets have no TextureImporter.
No auto127, enforce127 or bake127 support is claimed. Source export preferences and history
release decisions remain with the sender.

Unity 2022.3.22f1 CPU-only EditMode evidence under D:/blab/p127/UnityQualification.
Initial run/fresh.xml passed 53 with two headless skips. run/house.xml passed 51, skipped
three and failed atlas reload with a delayed UdonSharp callback. retry/isolated.xml passed
without the preceding replay. retry/preceding.xml reproduced it. RecordedSessionLeavesTheScene
now lets deferred setup finish while the object exists before and after reload.
final/candidate.xml passed all five targeted cases on the isolated house copy, including
PairedPollReturnsOnlyNativeSceneGeometry over real TCP with reconnect, immutable chunk tests,
paired preview, recorded replay and atlas reload. No exception suppressed.

The final joined trial ran all 58 EditMode cases in each project. See trialrun/freshFinal.xml
and trialrun/house.xml under the evidence directory above. Both passed 56 with zero failures.
The two existing skips require graphics and environment captures. The light volume test checks
missing-package guidance in the disposable project and verifies that installed Light Volumes
3.0.1 preserves components on incomplete input in the house. The replay inventory now requires
CompleteAtlasClearRejectsCorruptionAndReplaysOnce. All ten offline unitygate checks passed.
The paired socket fixture does not exercise a production C++ peer.

py -B bridges/unity/test_qualify_unity.py -v passed four tests. tools/unity_meta.py --check
passed. Hub joins the A5-fix patch against candidate, including the shared replay and stream
changes. The L8 and room qualification tests run only in the staged package.
