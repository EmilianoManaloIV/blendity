# 1287: Validate headless Unity replay results

- **Status:** integration
- **Authorization:** Hub assignment for Unity compatibility verification
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** Keep the SDK caller strict. Scope recognized omissions to the scratch headless runner.
- **Implementation:** Hub Unity gate worker
- **PR:** Pending

## Goal

Distinguish a complete headless run from failed tests or lost discovery.

## Scope

Result parsing and reporting in bridges/unity/run_replay_tests.py and focused tests in tests/artist126/unitygate.

## Acceptance criteria

Require the current replay fixture, including both lighting checks from 1278. Only the graphics and environment checks may be ignored in headless runs, each for its recorded reason. Report each omission separately. Reject malformed, incomplete, failed or inconclusive runs. SDK callers continue to require every result to pass.

## Tests and checks to run

Run Python unittest discovery, check the diff and evaluate saved 1278 and u376 XML reports offline. No engine launches.

## Risks and edge cases

A skipped root can conceal another outcome. Validate leaf identities, reasons, totals and failures. Keep future passing additions compatible.

## Documentation to update

changelog.d/1287-unity-replay-gate.md

## Outcome

Seven offline tests passed with py -B -m unittest discover -s tests/artist126/unitygate. The runner passed git diff --check.
The source synchronization test checks all 44 cases across both ReplayTests partial classes, including the 1278 lighting checks and BulkAssetsKeepLocallyAssignedTexture.
Under D:/blab/p126/unity126a/trials, headless parsing accepted 1281d_u376u.xml and reported two omissions. It rejected the failed Built-in 1281d and 1281e reports and earlier 42- and 43-case reports. SDK mode rejected all 13 reports sampled. No Unity launches or graphics and environment acceptance in this round.
