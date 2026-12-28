# 1126: Ten scene gallery and travel paths

- **Status:** in review
- **Authorization:** owner-approved 1.2.5 plan, Hub brief 1126
- **Requirements:** R-01, R-06, R-07, Q-03 through Q-06
- **Decisions:** ADR 0123 and 0134, no new format decision
- **Implementation:** CPU verification fixtures
- **PR:** joined by Hub

## Goal
Provide deterministic copies and independent expected observations for ten Live Link cases.

## Scope
Freeze Northlight, Freight, Festival, Mansion and Mixed from 439a18a3 inputs.
Add Outdoor, Night, Underwater, Character and VR. Keep receiver setup and injections
explicit. Never edit originals, start editors, install assets or change wire behavior.

## Likely files
- tools/ll125/gallery/ for preparation and checks
- examples/ll125/ for scene definitions and instructions

## Acceptance criteria
1. Reopen ten isolated scene copies and deterministic route records with stable IDs,
   clocks, capture poses, probes, local overrides and expected transitions.
2. Retain the prior inventory hashes, 41 triggers, 48 paths and 1400 rays,
   96 freight edges, 256 festival edges and 96 winners, two mansion groups and six mixed states.
3. Exercise four cells and teleport, sign and light edits, pool seams and restoration,
   pose and camera changes and stereo eye and range edits per Hub checks.md.
4. Reject changed inputs and damaged copies. Preserve user work and distinguish
   CPU checks from native, renderer, controller and headset evidence.

## Tests and checks to run
Generate twice, compare, corrupt a copy and verify rejection, recover in a fresh directory.
Hub runs native reopen, joined live matrix and platform checks. No runtime code changes.

## Risks and edge cases
Receiver-only bindings and staged edits need explicit setup. Preserve unrelated projects,
old peers and authored data. Keep Blender metadata separate from gameplay.

## Documentation to update
Gallery instructions and changelog.d/1126-ten-scene-gallery-and-travel-paths.md.

## Outcome
CPU generation, recovery and independent geometry checks passed. The checks in
tools/ll125/gallery/check.py cover pinned support points, sensor routes and copy failures.
Review prompted an ungrouped Freight control route and coupled Festival stage unload.
Hub retains final review evidence and schedules native, receiver and CI checks.
