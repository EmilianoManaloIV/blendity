# 1232: Angled fits

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 077 belongs to physics.
- **Requirements:** R-01, R-03, Q-03 through Q-06
- **Decisions:** ADR 0202 (detached collider values and provenance) and ADR 0123 (changelog fragments).
- **Implementation:** physics worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Fit rotated boxes or simple compounds to slopes, roofs and ramps. Verify boundaries, clearances, negative scale and unobstructed openings.

## Scope

Plan 077 covers angled fits. Coordinate with 002 Room fixture, 076 Optional physics. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/physics`, `tests/artist126/physics`, `stress/artist126/physics`, `tools/artist126/physics_checks`. Use only the relevant subset.

## Acceptance criteria

1. Fit rotated boxes or simple compounds to slopes, roofs and ramps. Verify boundaries, clearances, negative scale and unobstructed openings.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Wire src/scene/ac123/fit.cpp to a126_physics_angles.h and .cpp. Fit closed rectangular prisms from face axes in ac123::FitInput local space. Return ac123::FitResult for fit.cpp consider(). Refuse shear, malformed, degenerate and non-box shells. Test reflected pitched box bounds, clearance and cancellation.

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1232-angled-fits.md with the relevant guide changes under ADR 0123.

## Outcome

The producer accepts separate closed rectangular shells with eight corner vertices and triangle or quad faces. Unsupported topology, shear and partial selection fall back to existing producers. Clang accepted the module with C++17 and strict warnings. The fit.cpp candidate participates in normal evaluation after opening detection. After simplification and refit, the angled candidate uses a one-to-one corner correspondence to bound the final padded boxes. If it cannot prove a complete match for every shell and part, the existing distance check applies. Clang also accepted the updated fit orchestration. The independent full-fit regressions exposed false sampled wall gaps. Unpadded proven reconstructions including unchanged refits now retain explicit protection and route checks independently of those samples. build/physics/run.ps1 with Clang C++17 and the required mesh.cpp definitions extracted verbatim passed 251 checks (build/physics/angles-final.log), including the reflected ramp, excess limit and two-panel sweep with stable IDs on regeneration. Joined editor and matrix verification pending.

Independent code-reviewer reviewangles approved the corrected fit and regeneration regression for Hub integration.
