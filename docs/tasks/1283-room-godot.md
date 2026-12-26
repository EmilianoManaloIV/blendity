# 1283: Godot room acceptance

- **Status:** in review
- **Authorization:** Owner approved 1.2.6 plan 097, Hub assignment in wiring.json
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** Existing Live Link and ADR 0123 documentation workflow
- **Implementation:** roomgodot, sequential independent testing and review
- **PR:** Hub integration pending

## Goal

Observe the 1157 Office Ceiling fixture in a disposable Godot edited scene through production Live Link.

## Scope

Reuse the 1163 sender and verify missing, restored and staircase-deleted states. No shared edits, installation, editor launches by this worker or rendered acceptance claims.

## Likely files

Only tools/artist126/hub/room_godot, this spec and changelog.d/1283-room-godot.md.

## Acceptance criteria

1. Pin trial, source, executables, bridge, requests and editor observations. Refuse reused trials and incomplete or stale evidence.
2. Inspect native scene ownership, mesh surfaces, UV channels, active materials and recovered image data on both rooms and preserve the ramp.
3. Require staircase and helper removal on the restored connection with the baked room intact. Never grant acceptance from synthetic controls.

## Tests and checks to run

Run offline negative controls, source verification, changelog and diff checks. Hub reserves and witnesses live editor trials.

## Risks and edge cases

Early edits, reconnect races, bad UVs, stale nodes and mismatched pixels must fail closed.

## Documentation to update

Provide CLI and evidence limits in the tool README and a changelog fragment.

## Outcome

[Run and verification instructions](../../tools/artist126/hub/room_godot/README.md) cover a Compatibility editor and separate sender processes. The probe checks both native UV channels against the decoder. Fixture 1157 has no chart bake. Use --require-uv2 to require a second channel on every surface.

Windows passed ten offline rejection tests, fourteen existing 1163 controls, 1157 fixture verification and the changelog check. Independent testing found collapsed triangles and a managed material override path. Review identified winding, coverage and repeated sync gaps. The reviewer approved the fixes after checking the triangle and scene replacement checks and regression tests. Godot parsing, editor observations, live timing and the wider renderer matrix await reserved Hub trials.
