# 1328: Cross-engine recovery checks

- **Status:** in review
- **Authorization:** Hub assignment under owner-approved 1.2.6 plan 033–040
- **Requirements:** paired asset lifecycle and recovery 033–040
- **Decisions:** none needed
- **Implementation:** catalogqa
- **PR:** Hub integration pending

## Goal
Make sender and destination catalog drift reproducible before disposable native testing.

## Scope
Offline production wire and lifecycle checks only. Exclude product edits, engine execution, live data and deployment.

## Likely files
tools/artist126/hub/catalog, tests/artist126/catalogqa and matching fragment.

## Acceptance criteria
1. Exercise actual paired sender output and feed real receiver receipts back through source validation. Detect ID rounding, unsafe inventory above 2^53-1, incomplete frames and stale sessions.
2. Exercise retained edits, Restore, Unlink, two-way request and cancellation. Distinguish source eligibility from source confirmation.
3. Report which routes ran, which used native doubles and which require disposable engine checks. Provide reproducible commands and fail on unexpected results.

## Tests and checks to run
Run isolated C++17 and Python checks, applicable receiver suites, negative cases, diff and fragment checks. Geometry stress and broad builds are outside this offline tool change.

## Risks and edge cases
Never infer native durability or deletion authority from an acknowledgment. Keep unsupported routes visible.

## Documentation to update
Tool instructions and changelog.d/1328-catalogqa.md.

## Outcome
The offline runner passed on Windows, including 23 Unity bundle checks and five Blender scenarios. Five independent regressions covered malformed receipts, session changes and Unlink. Review added a sixth case for an empty handshake and a static guard for the Godot action override. Separate Blender catalog (21) and Unreal catalog (61) suites passed. See tools/artist126/hub/catalog/README.md for evidence limits and native follow-up. Godot is static only. Hub owns joined native checks, CI and publication.
