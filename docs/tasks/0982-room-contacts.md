# 0982: Room and outdoor doorway contacts

- **Status:** in review
- **Authorization:** Hub assignment for the owner's explicit collision and room workflow.
- **Requirements:** R-01, R-02, Q-01, Q-03
- **Decisions:** ADR 0196 and 0202

## Goal

Verify the player-sized opening between two rooms and an exterior exit without depending on a render-mesh fallback.

## Scope

Add an isolated regression to tests/test_physics.cpp. Use a closed-shell basic fit for two adjoining 4 m rooms and a separate floor. Leave production code unchanged.

## Acceptance criteria

1. A 0.30 m radius, 1.80 m high Jolt capsule can cross both openings and return. A jamb and the opposite outer wall stop it.
2. Toggle the saved wall collider during Play. Verify the independent floor still supports an object while walls are disabled.
3. Save and reopen both states, re-enable collision and check that wall contact returns.

## Tests and checks to run

Check the fragment and whitespace. Hub runs the joined physics group with Jolt and the reduced simulator.

## Risks and edge cases

The reduced simulator uses a sphere, so its result only covers horizontal clearance. The authored fixture does not exercise the Blockout cutting UI or the advanced Architecture preset.

## Evidence

The isolated WSL g++ C++17 syntax check of tests/test_physics.cpp, fragment applicability and whitespace checks passed. Joined solver runs remain pending with the Hub.
