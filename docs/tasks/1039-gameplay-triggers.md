# 1039: Gameplay triggers

- **Status:** approved
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Provide configurable collision, damage or healing, interaction, checkpoint and custom action events. Include sample counters, prompts and a local checkpoint adapter.

## Scope

Own Gameplay triggers within Gameplay and effects. Start inputs from 1012. Additional acceptance inputs from 1015, 1019. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- src/scene/vg124/gameplay.h
- src/scene/vg124/gameplay.cpp
- tests/vg124/test_1039.cpp
- docs/tasks/1039-gameplay-triggers.md
- changelog.d/1039-gameplay-triggers.md

## Acceptance criteria

1. A two-shape player gets one prompt and one checkpoint. Damage rate is time-based. Test cooldowns, two actors, re-entry, teleport, save, load and missing targets.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Gameplay and effects acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Implementation contract

Use the 1015 reduced actor event batch and 1019 local dispatch policies with 1012 effective fields.
GameplayActions is a Play-session adapter. Only explicit local bindings activate samples.
Count collision and custom actions per actor. Track one prompt per group until Exit or Cancel,
and remember the last checkpoint group per actor. Integrate positive rates on Enter and Stay
using the supplied step duration. Reject invalid durations and ignore camera/listener contacts.
A restored batch clears transient prompts and never fires actions. Persistent scene IO stores
authored profiles only. The project owns health, save slots and respawn.

Exercise two overlapping members, actor isolation, cooldown and session policies, teleport out
and back, cancellation, missing profile, unbound action, effective overrides and restore without
replaying checkpoints. Compare rate totals across different step sizes. Hub verifies joined
scene file round trips and Play routing with 1014, 1020 and 1053. Independent reviewer via METHOD.
