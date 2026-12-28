# 1248: Physics and placement acceptance

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 093 belongs to walk.
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** [0196](../decisions/0196-compound-colliders.md), [0203](../decisions/0203-collider-transport.md), [0204](../decisions/0204-explicit-colliders.md) and [0123](../decisions/0123-changelog-fragments.md).
- **Implementation:** walk worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Repeat mixed selections, snapping and stair walks with live receivers. Measure compound cost, collision counts and deletion of disabled components.

## Scope

Plan 093 covers physics and placement acceptance. Coordinate with 075 Mixed selections, 080 Traversal and cost, 086 Snapping, 089 Test infrastructure. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`tools/artist126/walk`, `tests/artist126/walk`, `stress/artist126/walk`, `tools/artist126/walk_checks`. Use only the relevant subset.

## Acceptance criteria

1. Repeat mixed selections, snapping and stair walks with live receivers. Measure compound cost, collision counts and deletion of disabled components.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1248-physics-and-placement-acceptance.md with the relevant guide changes under ADR 0123.

## Outcome

Implemented the [capture protocol](../../tools/artist126/walk/README.md) and
the [validator](../../tools/artist126/walk/check.py) on baseline
`727fe12adfed8370659e21271e9b94654251219c`. The template covers 24
receiver/stage combinations and 1,488 observations. Unity, Unreal and Godot
require native controller walks and CPU timing samples. Blender requires
scene metadata readback. The validator checks for retired ownership and
compares normalized final inventories across stages per destination. Every
placement row checks the Room and Draw Piece tools independently. The
capture inputs put architectural targets within the producer's 8 cm reach.

`py -3 -B -m unittest discover -s tests/artist126/walk` passed 22 tests with
isolated data, including four independent CLI checks. Timing samples are
limited to 2**52 ns so half-integer medians remain exact. Independent code
review is pending. Joined
Windows and Linux product checks, affected stress checks and live receiver
evidence are pending Hub scheduling on the combined candidate. Send the
complete run bundle and independent review receipt to 098.

## Focused implementation and evidence

Implement the standard library CLI in tools/artist126/walk/check.py per samples/walk.md. Supply a reproducible capture procedure and fixed expected observations independent of captured results. Require complete unique cases per receiver, matching revision and run, nonempty evidence references, valid finite numeric measurements and explicit live provenance. Never report fixture data as live. Check compatible-only application, cancel and Undo, empty, locked, duplicate and removed door physics in new and upgraded scenes. Compare numeric placement to known Free, Blockout wall/corner and Editor global on/off targets including reopen. Check straight, turning and spiral routes with landings in both directions, compare auto and manual under identical player settings, record cost and shape counts including over 64 and check disabled, removed and deleted shapes immediately in each update mode. Include applicable architecture matrix cases. Report measurements without timing thresholds. Test with python -B -m unittest discover -s tests/artist126/walk. Live qualification requires both --revision and --run pins. The report gives median, nearest-rank p95 and worst fixed-tick CPU cost for each timed case, including an authored 65-part compound. Run only isolated CPU checks here. Hub owns joined product runs and live evidence collection.
