# 0198: Validate body contacts, flight and recovery

- **Status:** accepted for the approved Studio plan
- **Date:** 2026-12-20
- **Requirements:** R-13

## Context
An edited jump can put a target on the floor while the solved foot slides. Measure both after saving and reloading the clip. An impact should disturb the pose before active motors restore it.

## Decision
For authored contact fixtures allow 2 mm planted drift and 5 mm stair height error. Sample animation in seconds, never compare frame numbers from different rates. Preserve unedited source bytes. Check ballistic apex within 2 cm of the prescribed flight and contact-free intervals explicitly. For the Jolt fixture check finite normalized rotations within 0.001, authored joint limits with 5 degrees solver slack, decaying response after a hit, and at most 2 cm final step drift. Report deviations separately. Do not raise thresholds to fit observations.

## Consequences
These criteria apply to the authored fixtures in [task 0876](../tasks/0876-body-recovery.md). Keep solver results separate from measurements of the reopened clip. A build without Jolt leaves impact recovery unverified. See [body physics](../../src/scene/body_physics.cpp), [the flight solver](../../src/scene/autophysics.cpp) and [ragdoll limits](../../src/scene/ragdoll.cpp).
