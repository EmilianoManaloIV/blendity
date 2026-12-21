# 0201: Collision storage and secondary motion checks

- **Status:** accepted for task 0875
- **Date:** 2026-12-21
- **Requirements:** R-13

## Context

The separation pass still needs the collider lists collected during chain stepping. Growing the armature vector can invalidate those lists. Each spring can introduce at most one new armature.

## Decision

Reserve space for the upper bound before borrowing any lists. Test four, five and eight distinct rigs, including contacts during separation. Keep the original timing tolerances from the task 0875 fixture.

Compare equal times at 30, 60 and 120 Hz and an isolated 100 ms step. Before solver changes, fix these scene-specific tolerances for the 0.6 m hanging chain. At rest and on a reset pose allow 0.1 mm drift. Allow 1 mm rigid segment error and 2 mm collision slack on stored contacts. After four still seconds allow 2 mm residual and 0.5 mm frame jitter. Compare tip positions at matched instants within 4 cm for smooth motion and 10 cm after a hitch. A stopped update must preserve pose. Soft tissue may stretch only within its configured bound plus 1 mm.

## Consequences

Scratch capacity grows with the number of spring chains even when they share an armature. The solver parameters and scene format stay unchanged. See [the original and corrected measurements](../tasks/0875-secondary-motion.md).
