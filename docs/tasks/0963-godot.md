# 0963: Godot Auto Colliders

- **Status:** in review
- **Authorization:** Owner approved 0932–0970 implementation on 2026-12-21 through Hub dispatch.
- **Requirements:** R-01, R-02, Q-01
- **Decisions:** ADR 0196 and 0935 transport contract
- **Implementation:** assigned Godot bridge worker
- **PR:** Hub integration pending

## Goal
Walk through a linked doorway and update native Godot collision without rebuilding the scene.

## Scope
Godot Live Link receiver and headless replay only. Keep legacy snapshots. Decline moving sets and unresolved materials.

## Likely files
bridges/godot/addons/blendity_livelink/link_applier.gd and link_discovery.gd, bridges/godot/ac123_test.gd and bridge README.

## Acceptance criteria
- Accept negotiated static box, sphere, Y capsule and convex hull sets in wire metres. Bind explicit physics materials, collision bits and overlap-only areas.
- Query a doorway before and after widening, a transformed prop and removal. Keep manual children and unrelated owners.
- Retire rejected replacements atomically. Ignore old sequences, handle duplicate delivery and reset on fresh sync.

## Tests and checks to run
Run isolated Godot headless replay and existing smoke in scratch. Hub owns joined Windows/Linux editor and suite checks. No fitting or stress changes.

## Risks and edge cases
Reject unsupported scale, malformed hulls, unknown materials and invalid IDs. Godot filtering differs for asymmetric masks. Document limits.

## Documentation to update
Bridge README and changelog.d/0963-godot.md.

## Outcome
Godot 4.7.2 headless replay passed 17 checks and the legacy smoke passed 70 messages. An independent test engineer found stale collision after nonuniform scale changes and confirmed the fix across 15 probes. Review caught zero-mask visibility and direct material injection in the test. Re-review passed after clearing the layer for zero masks and exercising the project setting. Hub owns joined live sender verification, CI and publication. Asymmetric pair filtering and physical response parity remain unverified.
