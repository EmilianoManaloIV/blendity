# 1235: Traversal and cost

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 080 belongs to physics.
- **Requirements:** R-01, R-03, Q-03 through Q-06
- **Decisions:** Apply existing ADRs. Record any new architectural decision before implementation.
- **Implementation:** physics worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Walk straight, L-shaped, U-shaped and spiral stairs up and down. Compare contact gaps, snagging, overhead clearance and CPU cost to manually fitted shapes.

## Scope

Plan 080 covers traversal and cost. Coordinate with 078 Stair choices, 079 Collision timing. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/physics`, `tests/artist126/physics`, `stress/artist126/physics`, `tools/artist126/physics_checks`. Use only the relevant subset.

## Acceptance criteria

1. Walk straight, L-shaped, U-shaped and spiral stairs up and down. Compare contact gaps, snagging, overhead clearance and CPU cost to manually fitted shapes.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

`tests/artist126/physics/a126_physics_walk.cpp` compares real `ac123::fit` Automatic output against hand-placed boxes. Sample the same centerline at intervals of at most 0.025 m, derive support heights from oriented boxes and hulls, then run `ac123::sweep_route` up and down with the same layered obstacles and avatar. Record sampled support gaps, step and drop heights, overhead margin, blockers, fit wall time and query wall time. No timing threshold applies (ADR 0056).

The straight and spiral fixtures have ten treads. L and U each have two four-tread flights and a shared landing. The CPU fixture checks centerline support and capsule clearance with explicit obstacles. Native ground contact, friction, player controllers and physics cost remain in joined live acceptance (round 1248). Check a reduced ceiling, a low obstruction, removed landing, too-tall step and cancellation with a previous candidate.

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1235-traversal-and-cost.md with the relevant guide changes under ADR 0123.

## Outcome

Independent testwalk passed the paired CPU fixtures including a 65th-shape trigger and solid control (build/physics/walk-final.log, 756 cumulative checks). Reviewwalk approved the corrected shallow tread classification and the new 20 mm step regression. The final isolated traversal run passed 127 checks (build/physics/walk-reviewed.log). The 25 mm centerline samples found no support gaps up or down. Minimum recorded overhead reserve was 0.25 m. Removed landings, low beams, snags and excessive steps triggered the expected failures.

| Route | Manual / fitted parts | Manual up / down ms | Fitted up / down ms |
|---|---|---|---|
| Straight | 10 / 1 | 2.116 / 1.936 | 20.543 / 21.691 |
| L | 9 / 3 | 2.102 / 1.756 | 17.332 / 14.586 |
| U | 9 / 3 | 2.148 / 1.753 | 16.791 / 15.880 |
| Spiral | 10 / 10 | 2.156 / 1.524 | 3.804 / 4.015 |

These are single-run Windows CPU wall times for the support sampling and sweep harness. Generated queries were slower in all four cases. The harness cannot establish continuous native controller contact or simulation costs. Joined editor and four-destination checks remain with Hub and walk 093.
