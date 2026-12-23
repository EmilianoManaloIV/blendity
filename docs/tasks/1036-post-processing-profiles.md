# 1036: Post-processing profiles

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Preview exposure, tint, contrast, saturation, bloom and vignette through a temporary per-camera effect stack. Map supported fields and flag pipeline gaps.

## Scope

Own Post-processing profiles within Gameplay and effects. Start inputs from 1012. Additional acceptance inputs from 1017, 1018. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- src/scene/vg124/postfx.h
- src/scene/vg124/postfx.cpp
- src/render/vg124/postfx.cpp
- tests/vg124/test_1036.cpp
- docs/tasks/1036-post-processing-profiles.md
- changelog.d/1036-post-processing-profiles.md

## Acceptance criteria

1. Walk from exterior through adjacent rooms to a higher-priority cellar. No seam flashes, shared-asset writes or permanent camera changes. Verify two independent cameras.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Gameplay and effects acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Implementation contract and focused checks

Use 1012 resolve_binding for the first ready post_processing profile in group order.
Sample one union depth per eligible camera/group using 1018 blend_channel per scalar.
Keep independent caller-owned state per camera, clear it on stop or removal.
PostFxFrame stores catalog units (neutral RGB tint, contrast and saturation are one).
Map RGB to grading gain, convert ratios to offsets, report clipping to native limits
(16 stops either way, contrast 0.01 to 2, saturation 0 to 2) and unresolved inputs.
Append grading, bloom and vignette to a temporary copy via existing contribute methods.
Runtime sampling and camera cache hooks belong to their respective integration owners.

Exercise vg124_1036 with adjacent boxes in one group, a priority overlap, a second
camera outside, binding overrides, cancellation, unsupported assets and range limits.
Inspect temporary CPU and card passes and prove the input stack remains unchanged.
Joined editor and graphics checks belong to Hub. Independent review pending.

Review follow-up under existing approval: cancel invalidated layers immediately even
at zero delta, preserve unrelated layers and ordinary exit fades. Cache resolved
fields while source profiles, overrides and ordered keys are unchanged.

## Review and evidence

Independent test-engineer supplied seven vg124_1036 cases. Independent code-reviewer
approved the revised sampler and tests after selective cancellation, binding cache
and rename-during-fade checks. Hub must convey group retirement to cancel_postfx
even when an exited group disappears mid-fade. Joined editor, saved-scene and GPU
verification remain with Hub. See the round return for build inputs and results.
