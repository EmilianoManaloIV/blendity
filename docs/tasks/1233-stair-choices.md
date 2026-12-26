# 1233: Stair choices

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 078 belongs to physics.
- **Requirements:** R-01, R-03, Q-03 through Q-06
- **Decisions:** Apply ADR 0204 and ADR 0242. Record any new architectural decision before implementation.
- **Implementation:** physics worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Choose automatically or override with Ramp, Individual Steps, Hybrid or Mesh. Preserve landings and report unsupported filtering for player versus prop collisions.

## Scope

Plan 078 covers stair choices. Coordinate with 077 Angled fits. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/physics`, `tests/artist126/physics`, `stress/artist126/physics`, `tools/artist126/physics_checks`. Also use src/scene/ac123/fit.cpp, fit.h and src/editor/ac123/controller.cpp as needed. Include src/editor/ac123/inspector.cpp, inspector.h and controller.h. Shared reflection via Hub and identity.

## Acceptance criteria

1. Choose automatically or override with Ramp, Individual Steps, Hybrid or Mesh. Preserve landings and report unsupported filtering for player versus prop collisions.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

a126_physics_stairs.h and .cpp. Use the existing fit_stairs solid parser for ordered treads and landings. Preserve legacy convert_to_ramp. Validate touching separate box shells by proving disjoint interiors before accepting shared seams. Automatic should attempt the ramp and fall back to steps if profile distance limits reject it. Keep all existing fit checks. Mesh uses the explicit static collision switch. Unsupported Hybrid reports a shared-shape fallback. Test choices, limits, filtering and invalid flights.

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1233-stair-choices.md with the relevant guide changes under ADR 0123.

## Outcome

Windows Clang syntax and the focused fitter suite passed (251 checks). The room producer staircase (16 vertices, 10 polygon faces) generated three parts in the linked fitter fixture. Independent teststairs passed all 374 cumulative checks (build/physics/stairs-final.log). The Stairs preset starts at 0.20 m missed distance for new previews. Saved profiles retain their own limits. The editor leaves unverified filter masks unset and warns on shared Hybrid. Joined editor, save/reopen and receiver checks remain pending.
Independent reviewer reviewstairs approved per-channel refit and batch warning fixes. Filtered edits require regeneration. An existing unfiltered fit cannot be reconciled to two independent filter channels.
