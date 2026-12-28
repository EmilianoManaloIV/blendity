# 1361: Bound cold startup for the paired room sender

- **Status:** in review
- **Authorization:** Hub start1361 assignment on 3a89f6bd7 under the approved 1.2.6 plan
- **Requirements:** 033–040 and 097 native verification support (task 1331)
- **Decisions:** none needed
- **Implementation:** start1361 integration worker
- **PR:** Hub integration for #556

## Goal
Allow slow diagnostic senders to pair within their grant. GPU opening alone took 55,494 and
56,354 ms in pairgo1 and pairbl1. Unity and Unreal trials ended without a live response
under the old 60-second limit. Those failures alone do not prove the sender would have paired.

## Scope
Only the shared diagnostic sender startup budget and offline regression tests.
Exclude product behavior, receiver wiring, CI fixes and live launches.

## Likely files
- tools/artist126/hub/paired/sender/pairbase.py (start)
- tests/artist126/pairbase/test_sender.py

## Acceptance criteria
1. A valid response after 60 seconds and before 180 can complete normal verification.
2. Stop polling at 180 seconds or the available slot budget, whichever comes first.
   Keep the five-second cleanup reserve and independent full-slot watchdog.
3. Missing output, early exit and invalid identity must fail without connection or receipt.
   Reap the child on failure. Preserve all existing checks.

## Tests and checks to run
Run py -B -m unittest discover -s tests/artist126/pairbase with simulated startup times,
then check fragments and whitespace. Hub owns native trials and platform checks.
No geometry or UI change requires stress testing.

## Risks and edge cases
A short slot must take precedence even when a response appears at the cutoff.
A longer allowance cannot repair a crashed sender.

## Documentation to update
changelog.d/1361-paired-startup.md. Diagnostic tooling only.

## Outcome
The simulated 179-second response failed on the base. All 17 offline tests passed after the change. Hub tracks independent review, live trials and CI separately.
