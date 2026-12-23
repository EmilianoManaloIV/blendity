# 1133: Volume, collision and traversal acceptance

- **Status:** approved for dispatch
- **Authorization:** owner-approved 1.2.5 plan, verification layer 12
- **Requirements:** R-01 (editor workflow), R-06 (no interchange format changes), R-07 (no new UI), Q-03 (regression tests), Q-04 through Q-06 (offline checks, no frame or undo changes)
- **Decisions:** ADR 0203, 0208, 0209
- **Implementation:** verification worker 1133
- **PR:** Hub

## Goal
Catch lost or duplicated collision, callbacks and local effects across edits and reconnect in four receivers.

## Scope
Read isolated receiver exports. Preserve existing peers and local data. No bridge, editor or protocol changes.

## Likely files
- tools/ll125/volumes/ Python verifier, tests and capture guide

## Acceptance criteria
1. Recheck Northlight, Freight, Festival, Mansion and Mixed against pinned Volume Group references. Verify selection and manual overrides, independent toggles and more than 64 parts.
2. Check disabled reconnect, single callbacks, camera, water, weather, navigation and shared cell lifetime. Distinguish Blender metadata and preview from gameplay.
3. Require 48 support paths and 1,400 helical samples per physics receiver. Report actual bidirectional controller walks separately.
4. Reject incomplete, replay or mismatched live evidence.

## Tests and checks to run
Use isolated synthetic exports for success, rejection and recovery. Hub runs joined live captures with 1070, 1098, 1106, 1114, 1122, 1126 and 1130, native regression and stress.

## Risks and edge cases
Export validation cannot establish provenance. Preserve raw logs and independently verify sender timing and scratch projects.

## Documentation to update
Capture guide and changelog.d/1133-volume-collision-and-traversal-acceptance.md.

## Outcome
Synthetic exports against pinned originals passed the CPU gate, including rejection and recovery. Independent testing and review identified Blender physics fields and inconsistent reconnect sessions, now covered by regressions. Hub retains joined live, controller, packaging, stress and CI verification.

## Joined integration follow-up
Hub authorized a live sandbox harness at 48a814e1 for j1130. Adapt the prior
VG124 receiver probes in tools/ll125/volumes, stage them in isolated scratch,
and exercise orchestration and rejection without launching editors. Preserve
raw measurements and separate runtime, controller and remaining manual gates.
Only Hub may schedule engine runs and heavy builds.

The joined sandbox stages the sender and four receivers and records raw stage
outputs. CPU preflight checked archived capture normalization, link planning,
source hashes and malformed input rejection. Joined build, engine and
supplemental observations require Hub slots. See tools/ll125/volumes/README.md.
