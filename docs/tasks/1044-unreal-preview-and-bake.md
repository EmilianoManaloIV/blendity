# 1044: Unreal preview and bake

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Add group matching, explicit Bake or Update and preview cleanup. Convert transient editor actors into persistent level references while preserving local Blueprint bindings.

## Scope

Own Unreal preview and bake within Transfer and engines. Start inputs from 1011, 1012. Additional acceptance inputs from 1045. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- bridges/unreal/BlendityLiveLink/Source/BlendityLiveLink/
- bridges/unreal/README.md
- tests/vg124/test_1044.cpp
- docs/tasks/1044-unreal-preview-and-bake.md
- changelog.d/1044-unreal-preview-and-bake.md

## Acceptance criteria

1. Bake twice, rename and reopen. No duplicate cooked actors, no orphan triggers or loss of manual references. Retain the winding regression and large compounds.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Transfer and engines acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Implementation and verification decisions

Use the existing Live Link panel for Bake or Update Blendity Volumes. Assemble bounded vg1 chunks with monotone per-group sequence and exact decimal IDs. Test replay, interruption, malformed geometry, stale source, removal, disabled members and a large compound in the portable protocol suite. Check the Unreal actor path in automation with repeated updates, changed labels, persistent identity and preview cleanup. Update only automatically authored data on the same runtime actor and refuse ambiguous matches or partial levels. Keep preview actions inert. The Hub owns engine execution, save/reopen, Blueprint and packaged checks. Independent test-engineer and code-reviewer follow implementation.

## Verification status

The editor automation `Blendity.LiveLink.VolumeBake` checks native axes, baked
actor persistence flags, label changes, stable identity, binding retention,
retirement and preview cleanup. The existing `Blendity.LiveLink.Replay` retains
the collision winding regression. Hub-side Unreal build, scratch save/reopen,
and PIE and cook checks remain pending.

The portable test uses the real 1011 encoder and 1012 catalog. Staged groups expire after 30 seconds without a chunk, retaining the sequence watermark. An incomplete group does not block other resolved groups. Inconsistent shared member IDs suppress both affected previews and updates until reconciled. The editor automation also selects a single sphere from an AC2 compound and removes its source before explicit retirement.

Use a single source scene per Unreal level. The vg1 stream lacks an immutable source-scene ID. The editor panel warns about this before baking. Names remain display-only.
