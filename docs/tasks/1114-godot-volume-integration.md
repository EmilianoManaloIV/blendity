# 1114: Godot volume integration

- **Status:** approved for dispatch
- **Authorization:** owner-approved 1.2.5 plan, Godot 1114
- **Requirements:** R-05 and R-10 camera appearance, R-06 persistence boundary, R-11 preserve local lighting, Q-03 tests, Q-04 and Q-06 runtime cost, Q-05 reversible overrides
- **Decisions:** ADR 0209 VG1, 0203 collision, 0123 fragments, 0134 verification
- **Implementation:** assigned Godot worker on 439a18a3
- **PR:** Hub integration

## Goal
Let Godot projects attach offline camera, sound, hazard, navigation, weather, water and scene behavior to committed Area3D groups.

## Scope
- In scope are local Resource bindings installed by game scripts, typed VG1 matching, occupancy, priority and restoration.
- Exclude sender changes, new messages, project migration, arbitrary remote asset resolution and renderer parity.

## Likely files
- bridges/godot/addons/blendity_livelink/volumes/ runtime and local resource scripts
- tools/ll125/tests/1114/ isolated game checks

## Acceptance criteria
1. Require a unique local group/profile match including v1 purpose, key and typed effective fields. Missing, disabled or mismatched bindings stay inert. Keep legacy camera and bus APIs.
2. One actor crossing adjoining sensors retains one visit and one local scene. Untagged static architecture triggers nothing. Apply camera, weather, water and audio overrides only to opted-in targets. Expose hazard ticks and local navigation changes.
3. Release owned outputs on cancellation, unbind or unload, respect intervening project edits and restore after restart with the sender absent.

## Tests and checks to run
- Exercise positive, mismatch, seam, unload and restart cases in a scratch Godot project. Repeat exported launches twice under Hub allocation alongside the existing volume tests.
- Check fragments and whitespace locally. Hub verifies joined receiver, packaging and platform suites.

## Risks and edge cases
Avoid per-frame scene scans, duplicate actions, missing or freed targets, peer-selected paths, shared environment edits and stale state after tree exit. Scene instantiation cost depends on local content.

## Documentation to update
- changelog.d/1114-godot-volume-integration.md and game fixture usage.

## Outcome
Implemented discrete local profiles and the [scratch game](../../tools/ll125/tests/1114/README.md).
Independent source tests found and rechecked fixes for stale registration on tree exit and
a same-frame project edit lost during fallback. The CPU package check found the five
required scripts, rejected each omission and passed after restoration. Fragment and
whitespace checks passed. Hub verification remains open for engine execution, a saved
live scene, export, two offline launches and the integrated receiver. See the Hub
return for the tested revision and review verdict.
