# 1234: Collision timing

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 079 belongs to physics.
- **Requirements:** R-01, R-03, Q-03 through Q-06
- **Decisions:** Apply ADR 0204 and ADR 0242. Record any new architectural decision before implementation.
- **Implementation:** physics worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Implement Adaptive, Continuous and Manual. Move existing shapes immediately, avoid rebuilding complex physics from simplified previews and remove disabled collision immediately.

## Scope

Plan 079 covers collision timing. Coordinate with 005 Revision rules, 022 Geometry previews, 076 Optional physics. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/physics`, `tests/artist126/physics`, `stress/artist126/physics`, `tools/artist126/physics_checks`. Also use src/scene/ac123/fit.cpp, fit.h and src/editor/ac123/controller.cpp as needed. Include src/editor/ac123/inspector.cpp, inspector.h and controller.h. Shared reflection via Hub and identity.

## Acceptance criteria

1. Implement Adaptive, Continuous and Manual. Move existing shapes immediately, avoid rebuilding complex physics from simplified previews and remove disabled collision immediately.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

a126_physics_timing.h and .cpp. Per-owner state with revision gating and explicit actions. Controller::tick receives authoritative evaluated geometry. Never add missing components or replace manually sized primitives. Refit saved compounds through the preview/Apply boundary. Use the existing single collider fit action for regeneration. Test drag, final, preview, stale, Manual regeneration, removal and re-enable.

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1234-collision-timing.md with the relevant guide changes under ADR 0123.

## Outcome

The per-owner timing state in a126_physics_timing.cpp passed a strict Clang C++17 syntax check. It requires identity-validated revisions from Controller and invalidates pending fit tickets on newer observations, cancellation or retirement. Independent testtiming passed 259 checks in build/physics/timing/result.log. The aggregate reached 633 checks before the traversal additions. Reviewtiming approved after fixes for pending evaluation, deformation revisions, stale state across Undo commits and persisted fitted dimensions. Legacy matching dimensions are recorded on the first subsequent geometry edit. Controller and two new headless editor tests passed Clang syntax using build/physics/shared.json, with the exact shared changes requested in C:/blab/p126/requests/physics.md. Hub must apply the shared hunks and run these editor tests, save/reopen, Undo and live receiver checks.
