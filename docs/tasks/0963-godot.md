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
- Hub follow-up for joined 879f8c1e requires the bridge version and skins capability on the same source line in the Godot hello. Preserve all fields, values and ordering.
- Joined verification follow-up authorized by Hub for e38af8a5. During reconnect a camera or light child can have a Boolean blendity_part marker. Skip non-role markers while finding generated children. Refreshing a light must also preserve collision siblings. Clear later generated collision on the same owner and preserve the marked child without script errors.
- Hub follow-up for joined-e38/35.md requires validating the original top-level AC2 id as a positive integer token through 9007199254740991 regardless of field order. An invalid identity requires resync, with collision and latest sequence untouched.

## Tests and checks to run
Feed raw removals with 868.0, 868.000000000000000001 and 9007199254740990.5 through the stream. Verify retained collision and sequence, fresh sync and valid integer removal. Replay native and reconnect captures.

Replay the 0961 native and reconnect streams via Godot headless in scratch. Fail on script errors even with exit code zero. Add a regression with a Boolean marker before a collider and query removal.

For the packaging fix, run `py -3 -B tools/test_package_bridges.py` unchanged and compare the offer before and after ignoring indentation and line breaks. Hub owns runtime checks.

Run isolated Godot headless replay and existing smoke in scratch. Hub owns joined Windows/Linux editor and suite checks. No fitting or stress changes.

## Risks and edge cases
Reject unsupported scale, malformed hulls, unknown materials and invalid IDs. Godot filtering differs for asymmetric masks. Document limits.

## Documentation to update
Bridge README and changelog.d/0963-godot.md.

## Outcome
Godot 4.7.2 headless replay passed 17 checks and the legacy smoke passed 70 messages. An independent test engineer found stale collision after nonuniform scale changes and confirmed the fix across 15 probes. Review caught zero-mask visibility and direct material injection in the test. Re-review passed after clearing the layer for zero masks and exercising the project setting. Hub owns joined live sender verification, CI and publication. Asymmetric pair filtering and physical response parity remain unverified.

Packaging follow-up passed both unchanged package tests locally. Independent review confirmed unchanged field order, values and serialization. Joined verification remains with Hub.

Joined reconnect replay exposed Boolean marker comparisons in collision cleanup. The new regression failed removal and light creation before the fix. With typed role checks, all 20 Godot checks, the 70-message smoke, awake and sleeping contact probes, and native sender captures (51 frames and 33 + 50 across reconnect) passed. Independent review passed. The receiver used the joined plugin with this fix. Simultaneous editor connection and full building routes remain unverified.

The joined-e38/35.md owner identity finding reproduced on all three reported fractions and exponent notation. Raw token validation preserved collision and sequence state in all four cases. Independent review passed. Godot 4.7.2 passed 30 checks, the 70-message smoke, native and reconnect streams and both live physics probes after the fix.
