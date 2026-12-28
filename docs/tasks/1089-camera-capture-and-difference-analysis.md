# 1089: Camera capture and difference analysis

- **Status:** in review
- **Authorization:** 1.2.5 Hub assignment 1089 at 439a18a3
- **Requirements:** R-01, R-06, R-07, Q-03 through Q-06
- **Decisions:** ADR 0055, 0123, 0134, 0216 (1068)
- **Implementation:** assigned editor worker
- **PR:** Hub integration

## Goal
Freeze an applied Blendity camera frame and locate differences against a matching receiver readback.

## Scope
- Capture owned snapshots from completed render buffers. Check 1068 metadata before scoring, compare aligned crops and return masked per-pixel maps and statistics. Run on demand off the editor thread with cancellation (Q-04, Q-06).
- Workspace presentation and commands belong to 1083 and 1090 (R-01, R-07). No project IO, protocol change, asset writes or undoable edits (R-06, Q-05). Native render scheduling and receiver readback stay with callers.

## Likely files
- src/editor/ll125/ll125_compare.h and .cpp
- tests/ll125/test_1089.cpp

## Acceptance criteria
1. Identical frames measure zero. Flag shifted camera metadata before producing any map. Pixel shifts change silhouette and overlapping depths yield metre errors.
2. Separate missing lamp, inverted normal and changed material fixtures produce localized lighting or display errors. Report absolute linear luminance, relative nonblack median and display CIEDE2000 separately. Masks exclude samples from maps and aggregates.
3. Reject missing or invalid data and empty selections. Cancellation and failed refresh preserve the previous reference. Explicit RGB-only inputs permit color measurements with geometry unavailable. Never infer parity or cause from a score.

## Tests and checks to run
Run ll125_1089 with synthetic captures and color reference pairs (Q-03), fragment validation and independent review. Hub runs joined Windows and Linux tests, CI, responsiveness, actual matched scene captures with 1079/1080 and receiver profiles.

## Risks and edge cases
Check eye, pose, stale revision, black patches, background depth, invalid numbers and image bounds. Callers must supply actual settings, decoded pixels and appropriate calibration masks. Linear capture requires a fully shaded crop. Unshaded HDR pixels such as sky reject the entire crop before masking. Include sky in joined rejection checks and retry with a fully shaded crop. No automatic image registration or artistic thresholds.

## Documentation to update
changelog.d/1089-camera-capture-and-difference-analysis.md

## Outcome
Independent test engineer supplied ten synthetic cases. Fragment validation passed. Independent static review approved the implementation. Hub tracks pending native execution and joined checks in the 1089 return.
