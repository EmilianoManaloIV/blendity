# 0955: Auto Collider part tools

- **Status:** approved for dispatch, in review
- **Authorization:** owner approval of 1.2.3 rounds 0932 through 0970
- **Requirements:** R-01, R-02, R-03, Q-05
- **Decisions:** ADR 0196 and 0932 model contract
- **Implementation:** assigned editor module
- **PR:** Hub integration pending

## Goal
Edit one collider at a time while retaining stable IDs and marking openings and omitted source faces.

## Scope
- In scope are local authoring commands, detached gestures, selection and drawing callbacks.
- Editor bindings, scene installation, clearance checks and serialization belong to integration and downstream tasks.

## Likely files
- src/editor/ac123/parts.h and parts.cpp
- tests/ac123/test_parts.cpp

## Acceptance criteria
1. Select by ID. Snap move deltas, rotation angles and resize values from gesture start. Preserve unrelated parts and mark geometric edits manual.
2. Add with fresh ID, delete, lock and unlock. Reject locked mutations, invalid dimensions and budget overflow. Split boxes on local axes and merge only matching adjacent boxes without filling gaps.
3. Draw a snapped protective box from two corners and toggle known excluded faces. Emit distinct local wire outlines.
4. Cancel, stale tokens, invalid previews and no changes produce zero installs. Confirmation offers one atomic Undo callback per successful gesture.
5. Existing affected suites and editor stress show no regression.

## Tests and checks to run
Independent native command tests, joined Windows and Linux editor tests, editor stress and both keymaps through Hub. Check scene Undo and redo after each tool.

## Risks and edge cases
Rotated splits, near misses, invalid floats, orphan face IDs, high-water exhaustion and scene switches. Revalidate openings before scene installation.

## Documentation to update
changelog.d/0955-parts.md

## Outcome
The independent test engineer supplied five cases. Review identified large-coordinate rounding,
duplicate face records and stale settings. Added a sixth case and extended the exclusion checks.
Fragment and whitespace checks pass. Joined native execution and editor verification remain with Hub.
