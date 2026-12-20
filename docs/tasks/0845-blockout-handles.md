# 0845: Direct Blockout dimensions across piece families

- **Status:** approved
- **Authorization:** Owner assignment for L-stair flexibility across Blockout.
- **Requirements:** R-02, R-07, R-08
- **Decisions:** ADR 0179, 0190
- **Implementation:** Hub geometry and editor, independent tests and review.
- **PR:** pending

## Goal
Edit useful dimensions in the Scene with the same control over each part as L stairs.

## Scope
Give U stairs independent runs, landing depth, handedness and width. Expose existing dimensional settings of the other architectural families, rooms, arches and openings on the piece. Keep primitive face, radius and outline handles. Mesh references keep their source geometry and transform tools.

## Likely files
src/scene/blockout_object.cpp, blockout_presets.cpp, src/editor/blockout_handles.cpp, adjust_last.cpp, tests/test_blockout.cpp.

## Acceptance criteria
1. Both U turns preserve the foot. Zero upper run follows the lower until dragging either independently.
2. Each preset exposes its meaningful dimensions. Secondary handles preserve unrelated settings and respect shape limits.
3. Numeric values agree with Scene handles. Verify undo, redo, save and reload. Keep legacy geometry at defaults.

## Tests and checks to run
Blockout, editor and HCI groups on Windows and Linux, quick Blockout stress, independent review of placement, bounds and legacy compatibility.

## Risks and edge cases
Narrow landings, negative axes, scaled rooms, zero automatic values, outlines, overlapping handles and old scenes.

## Documentation to update
ADR 0190, Blockout guide, Learn and changelog.d/0845-blockout-handles.md.

## Outcome
Pending verification.
