# 1038: Environment and water

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Support local fog and lighting overrides where available. Define weather, water surface, underwater profile, buoyancy and swim hooks through local bindings.

## Scope

Own Environment and water within Gameplay and effects. Start inputs from 1012. Additional acceptance inputs from 1017, 1018, 1019. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- src/scene/vg124/environment.h
- src/scene/vg124/environment.cpp
- tests/vg124/test_1038.cpp
- docs/tasks/1038-environment-and-water.md
- changelog.d/1038-environment-and-water.md

## Acceptance criteria

1. Test eye versus body crossings at a waterline and stacked interiors. Never enable simulated buoyancy or weather without a handler. Restore on exit.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Gameplay and effects acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Runtime contract and focused checks

Use 1017 filtered group depths in metres and 1018 scalar compositing over a fresh EnvironmentSettings baseline per camera. First explicit field per group wins. Density selects exponential fog, light sets world strength. Water uses world Y strictly below surface (default zero), with independent camera and body flags defaulting on. Choose the highest priority eligible water per target, smaller group ID on ties. Hook keys resolve only to local v1 callbacks for weather, surface, underwater, buoyancy and swim. Send a null profile on retirement and reset. These continuous overrides are separate from 1019 one-shot dispatch. Reset before disposal or target replacement.

Check stacked lights, density and colour restoration, missing and disabled profiles, overrides, NaN, dry equality, eye-only and body-only crossings, hook replacement and teardown, unbound requests and empty scenes. Hub owns Play and joined verification.

Use an empty environment key for native fog and light. A nonempty environment key requests a weather handler instead. Water reports geometry even when no hook is installed. A key maps to the matching hook and profile purpose at v1. Rebinding restores any active old handler first. Handlers must outlive the mixer, avoid reentry and never throw. Reset keeps registrations for the next target. The application uses the transient frame on the active Play camera, with no saved settings edits. The runtime and renderer connections are coordinated separately by 1020 and the Hub.
