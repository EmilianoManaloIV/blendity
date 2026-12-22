# 0976: Distinguish solid collision from trigger volumes

- **Status:** in review
- **Authorization:** Owner clarified that role colors apply only during collider preview and requested separate visibility and collision controls. Hub assigned round 0976 on the 1.2.3 candidate.
- **Requirements:** Q-05, R-01, R-02
- **Decisions:** ADR 0196 and ADR 0202

## Scope

Use red outlines for solid collision and green for trigger volumes in basic Preview Colliders and advanced Collision inspection only. Keep the source mesh and its material unchanged. Retain depth and clipping behavior, selection emphasis, and independent diagnostic state cues.

Allow users to hide and show the preview without cancelling it, changing the selected overlay, creating an Undo entry or modifying saved collision. Expose the existing component enabled flag as a separate collision control. Preserve scene serialization and restore the flag through Undo and Redo. Per the owner's clarification, collision requires an explicit enabled component. Make the single Collider shortcut and component removal path discoverable. Round 0977 owns runtime physics and contact tests.

## Acceptance and checks

- A visible solid and a trigger remain distinguishable in one advanced preview, including hulls. Ordinary saved wires, non-collision overlays and the Scene view outside preview retain their previous appearance.
- Draw the actual collider shape separately from the render mesh. Respect disabled, inactive and invalidated components.
- Test preview hide/show and the independence of the saved collision flag. Verify persisted component state, Undo, Redo and single Collider precedence.
- Exercise the overlay through raster tests. Verify the changelog fragment and the staged diff. Hub runs the joined editor and native suites and reviews scene presentation.

## Worker verification

The isolated Clang 21 harness ran the six overlay tests with 650 checks and zero failures. The changed editor and test translation units passed C++17 syntax checks. The Hub still needs to run the full editor tests for Undo and persistence, review the integrated controls, and verify Play against 0977.
