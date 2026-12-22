# 0968: Auto Colliders performance and stress

- **Status:** in review
- **Authorization:** owner approved 0932–0970 implementation via Hub dispatch
- **Requirements:** Q-04, C-02, C-04
- **Decisions:** ADR 0056, 0196
- **Implementation:** task worker
- **PR:** Hub pending

## Goal
Identify slower previews and physics and show how the editor responds through repeated edits and cancellation.

## Scope
- In scope are 0934 matched summaries, regression triage and a separate native headless session.
- Hub owns actual timing, platform builds and publication. No product changes.

## Likely files
- stress/ac123/, tools/ac123/compare.py and tests/ac123/test_stress.cpp

## Acceptance criteria
1. Compare matched cold, warm, batch, edit and supported physics distributions. Reject incompatible or incomplete captures. Report parts, peak memory, median and p95. Flag preview or physics p95 increases strictly over 10 percent for repeat and investigation.
2. Record headless frame durations and resident memory around cancellation and after a long session. Surface failures and missing evidence.
3. Existing tests and stress checks show no regressions.

## Tests and checks to run
- Synthetic summaries and malformed pairs, threshold and zero controls, native ac123_stress and editor groups on Windows and Linux, full CI.
- Hub runs ac123, physics and editor stress in scratch, checks problem counts and archives raw evidence.

## Risks and edge cases
Keep unsupported backends, changed workloads and headless observations separate. Cancellation may race completion. Resident growth alone cannot prove a leak.

## Documentation to update
changelog.d/0968-stress.md and stress runner instructions.

## Outcome
Independent test engineer added five passing synthetic checks in stress/ac123/test_session.py. Worker replayed synthetic raw pairs through 0934 and prepared the two 0933 door inputs. See stress/ac123/README.md for commands. Native compilation, session completion, timing evidence, regression investigation, CI and publication remain Hub gates.
