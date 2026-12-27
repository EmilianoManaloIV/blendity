# 1411: Observe Mansion landmarks in retained pilot pixels

- **Status:** in review
- **Authorization:** Hub assignment for 1.2.5 follow-up to 1397
- **Requirements:** R-05, Q-03, Q-05, task 1132
- **Decisions:** ADR 0123, ADR 0134
- **Implementation:** planning task for cross-renderer camera verification
- **PR:** #555 via Hub

## Goal
Distinguish geometric camera agreement from landmark evidence in actual pixels.

## Scope
Read-only CPU observation of both Mansion pilot ticks. No renderer, acceptance consumer, material or shader edits.

## Likely files
tools/ll125/visual/landmarks.py and test_landmarks.py.

## Acceptance criteria
1. Bind to the complete audited pilot, original revision, binaries and image hashes. Reject interrupted, stale or altered inputs.
2. Project calibrated world-space Mansion geometry with each observed camera using its own matrix convention and a common top-left pixel grid. Report off-screen and unobservable probes explicitly.
3. Measure edges independently on both sides at both ticks. Report displacement against the one-pixel limit. Missing, weak, shifted or ambiguous observations cannot count as agreement. Always retain blocked status.

## Tests and checks to run
CPU fixtures for projection, invalid inputs, shifted and missing features. Replay retained pilots with negative controls. Independent testing then review. Hub owns native and joined checks.

## Risks and edge cases
The Gallery and Alarm trigger points are not visible fiducials. Shading edges can mimic geometry. Preserve uncertainty and require human review.

## Documentation to update
changelog.d/1411-mansion-landmarks.md and Hub handoff.

## Outcome
On 5195e8156, py -B -m unittest discover -s tools/ll125/visual -p test_landmarks.py
passed all five independent CPU tests. Independent review approved blocked diagnostics.
The replay fixture mocks upstream audit and EXR decoding. Separate unmocked
landmarks.replay with negatives=True on the 50df53415 first, repeat and reconnect
pilots found all six Unity boundary candidates per tick within 0.46 px. All 36
blank and three-pixel shift controls behaved as expected. The interrupted pilot
was rejected. No paired measurements resolved because the Blendity gradients
were ambiguous at every probe. Gallery is a trigger at image center and Alarm
is out of view. No parity or qualification credit.

Use landmarks.py PILOT GALLERY --revision SHA --editor EDITOR_SHA256
--unity UNITY_SHA256 --negatives with the original pilot pins. The 0.01 linear
RGB minimum and twofold peak prominence are diagnostic filters. Before acceptance
the Hub needs independently identifiable visible landmarks and calibrated scene
targets in fresh joined captures, plus the remaining 1397 checks and human review.
