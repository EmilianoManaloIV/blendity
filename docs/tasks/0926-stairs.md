# 0926: Distinguish stair clearance from unresolved geometry

- **Status:** in review
- **Authorization:** 1.2.2 tasks 0889 and 0910
- **Requirements:** B-06, Q-03, Q-04, Q-06
- **Decisions:** ADR 0123 and ADR 0134
- **PR:** #549

## Scope and acceptance

Reproduce the exact Stairs L case at seed 442. Measure every corner of both faces along both face normals in double precision, independent of face numbers. Keep the existing proximity warning, tolerance, geometry, labels and fallback rules. Separate a positive projected clearance from an inconclusive result. Check coincident, crossing, separated and reversed examples. Trace why the tiny faces and unresolved region remain, including adjacent seeds for comparison. Do not change geometry on the strength of a clearance measurement. Require independent review and run the selected full and reduced stress routes.

## Outcome

Repeat the [0889 seed replay](0889-blockout.md) with preset 6 and seeds 440 through 444 individually. The full Windows exact path reports both projected gaps for 442 in addition to the original plane distances. Both pairs have separated intervals on each outward axis. All triangles formed from the face vertices lie within their respective intervals. This checks the flagged pairs only. It does not rule out other defects. Reversed or degenerate normals and gaps indistinguishable from roundoff are inconclusive. The overlap judge still reports the original warning.

A diagnostic build traced the exact path through [the outline check](../../src/scene/blockout_faces.cpp). Region 343's four-corner strip has short sides measuring 57.32 and 57.42 micrometres in its projected plane. Both are below the 60.73 micrometre cutoff for comparing adjacent corners. The shortened outline has two corners, so validation rejects it before ear clipping. The first pass reports one region given up and no open edges. The next pass keeps the two input triangles. Both trip the stress test's area divided by longest edge check. The final mesh has 131 faces and volume 38.47679490 cubic metres. The nearby seeds each report zero exact-path issues. The 0.08 m Field case at seed 442 still reports 224 unresolved places. Neither the geometry nor the thresholds changed.

Independent review prompted an explicit inconclusive result without zero placeholders. All 27 new checks passed in full and reduced Windows and dependency-free Linux. The existing round 655 checks passed (29 full, 16 on each reduced build). Both reduced builds reported that the exact preset path was unavailable. Their grid runs do not establish exact-path behavior.

The complete Blockout group passed in incremental release builds with 21,761 checks on full Windows, 16,954 on reduced Windows and 16,957 on reduced Linux. These shared-host runs establish functional results only.
