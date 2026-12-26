## 2026-12-25 (round 1248): Live physics and placement acceptance

**Asked:** Repeat mixed selection, snapping and stair walks with live receivers,
measure compound cost and verify removal of disabled collision.

**Added (task 1248, ADRs 0196, 0203 and 0204)**
- A reference fixture and capture procedure for native receiver physics and
  Blender collider metadata across the six connection and persistence stages.
- A validator that checks actual observations against the reference and
  reports stair and 65-part compound CPU step costs. Placement checks
  capture separate Room and Draw Piece observations.

**Checked:** 22 isolated Python tests, including four independent CLI checks.
The Hub owns the joined editor,
stress and live receiver runs.

<!-- tools/README.md -->
append:
## Live physics and placement acceptance

Use `py -3 -B tools/artist126/walk/check.py --plan` to prepare the
[1248 capture](artist126/walk/README.md). Check a filled capture using the
joined `--revision` and `--run` ID.
