## 2026-12-20 (round 875): Multiple rigs and secondary motion

**Asked:** Check hair and soft tissue stability across rigs and frame rates.

**Changed (task 0875, ADR 0201)**
- Reserve room for all participating armatures before the hair solver borrows their collision lists.
- Added independent four-, five- and eight-rig collision cases, repeated PMX character import, timed swing comparisons and jiggle checks.

**Checked:** Linux AddressSanitizer reproduced a use after free with five and eight rigs. After the fix, four, five and eight rigs passed all 1,275 focused checks. See task 0875 for scope.
