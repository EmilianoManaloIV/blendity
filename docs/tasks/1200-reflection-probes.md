# 1200: Reflection probes

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 045 belongs to probes.
- **Requirements:** R-05, R-11, Q-03 through Q-06
- **Decisions:** ADR 0099 (Reflection Probe component and cubemap), ADR 0214 (Live Link capture provenance), ADR 0123 (documentation fragments).
- **Implementation:** probes worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Expose existing probe creation clearly. Transfer shapes, influence bounds, settings and compatible captures. Flag local recapture when necessary.

## Scope

Plan 045 covers reflection probes. Coordinate with 003 Identity, 041 Lighting policies. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/probes`, `tests/artist126/probes`, `stress/artist126/probes`, `tools/artist126/probes_checks`. Use only the relevant subset.

## Acceptance criteria

1. Expose existing probe creation clearly. Transfer shapes, influence bounds, settings and compatible captures. Flag local recapture when necessary.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1200-reflection-probes.md with the relevant guide changes under ADR 0123.

## Outcome

The probe module and its fixture passed C++17 syntax checks with Windows Clang. Joined tests and independent review are pending.

## Focused verification

Use ll125 probe_placement, ProbeCapture and probe_body. Check scaled offset box, settings, fresh capture and stale placement fallback. Locate creation action and supply Hub menu hook.
Exercise src/editor/artist126/probes/a126_probes_1200.cpp through tests/artist126/probes/a126_probes_test_1200.cpp. Keep policy decisions at the caller. Joined receiver, UI, Undo and render evidence remains with Hub.
Hub assigned src/editor/lighting.cpp for bake capture, invalidation and publication after job completion. Verify against the companion editor.h and session integration patch using a compiler overlay.

## Capture and fallback contract

Snapshot the enabled native Reflection Probe placement on the scene thread using
the reflection lighting key for the same bake job. Encode only fully completed
cubes on the worker. The inline v1 cube is limited to 128 texels per face edge and
a body small enough to fit the Godot receiver's 4 MiB JSON line with envelope headroom.
Legacy, imported, custom, oversize, partial or stale capture data leaves a
configuration-only body. A reopened scene requires fresh transfer provenance.
Existing local bake data is still available through its normal renderer and file
paths. Number the placement and any included cube with the same wire revision.
A current body with `capture: null` requests a local recapture through the agreed
lighting policy, which governs when the destination starts its bake.

Hub menu and session wiring use `Editor::create_object("Reflection Probe")` and
the existing **Refresh This Probe** Inspector action. The receiving integration
must preserve a working local bake when an incoming capture is unusable.

test1200 and review1200 independently verified the candidate. Combined Linux harness passed 259 checks including mask, frozen far clip and wire size. Unsupported masks, splat extents or out-of-range geometry retain placement with local recapture. Editor actions and receiver apply await the joined Hub patch.
