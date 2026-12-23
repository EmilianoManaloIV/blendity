# 1045: Unreal runtime module

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Supply a runtime module with per-member overlap proxies where aggregate collision cannot identify a subset, Blueprint delegates, post-process weights and audio hooks.

## Scope

Own Unreal runtime module within Transfer and engines. Start inputs from 1011, 1012. Additional acceptance inputs from 1015, 1018, 1019. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- bridges/unreal/BlendityLiveLink/Source/BlendityVolumes/
- bridges/unreal/BlendityLiveLink/BlendityLiveLink.uplugin
- tests/vg124/test_1045.cpp
- docs/tasks/1045-unreal-runtime-module.md
- changelog.d/1045-unreal-runtime-module.md

## Acceptance criteria

1. PIE and packaged map generate matching entry and exit events across seams. A subset cannot activate from another shape. Runtime works without the editor connection.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Transfer and engines acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Runtime design and verification

Store resolved world-space shapes on one map actor per group. Build query-only proxies at BeginPlay and union actual actor overlaps after physics. Compare two complete snapshots per actor. Test duplicate contacts, same-step seam exchange, final exit, initial restoration and cancellation with the portable reducer. In PIE and cooked Development, disconnect Live Link, cross adjacent boxes with a multi-component pawn and touch an excluded part. Check one enter, no seam exit, one final exit and inert unbound effects. Repeat with a convex member and verify transition weights and local audio cleanup. Hub coordinates engine tests and independent review.

### Binding and limits

Set LocalBindings on the baked level actor with exact v1 purpose and key. Bind OnEnter, OnStay, OnExit and OnCancel for gameplay. OnAudio targets the local player controller and OnPostProcess targets its camera manager. Both emit normalized weights including final zero. A destroyed target can be null on cleanup. The project handler validates FieldsJson, applies its policy and combines groups by Priority and GroupId. The runtime never loads a remote asset. Axis-aligned boxes use exposed union faces as in 1018. Other shapes use maximum individual interior depth. Overlap membership remains independent of spatial weight. Both physics participants need overlap events enabled. Group mask bits map to Unreal collision channel indices.

OnEnter, OnStay and OnExit are locally filtered events. Trigger profiles default to enter and exit. The runtime applies trigger flags, once_per_visit and cooldown before delivery per actor and profile. OnCancel is cleanup only. IsEffectBound reports false for missing keys, unsupported identities and absent delegate subscriptions. No unfiltered remote action endpoint is exposed.
