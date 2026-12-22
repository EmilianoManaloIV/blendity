# 0992 Grouped Blockout command selection

- **Status** In review
- **Authorization** Owner requested checks of grouped selection across features. Hub authorized the confirmed cross-edit correction.
- **Requirements** B-03, B-05
- **Decisions** ADR 0129 and ADR 0206

## Findings and scope

A folder inside Blockout A selected alone reaches neither the piece nor direct root case in the material command. Its fallback then updates every Blockout including unrelated B. Selecting a group above a subset of roots risks the same error for build settings. Inspect current selection contracts, including Bake and Apply Scale.

Preserve explicit piece overrides. Resolve organizational selections to their nearest Blockout or contained Blockout roots without repeated edits when both a parent and descendant are selected. Keep explicit-only commands safe. Only use global authoring defaults when the existing command supports empty selection. Preserve informational and non-mutating queries. Coordinate shared selection behavior with the companion work.

## Evidence and ownership

| Scope | Files |
| --- | --- |
| Command scope | src/editor/blockout_editor.cpp |
| Isolated tests and registration | tests/test_blockout_selection.cpp and tests/test_blockout_parts.cpp |
| Documentation | changelog.d/0992-blockout-selection.md |

Test hierarchy, accidental cross-edit, nested selections, duplicate roots, undo and Bake scope with headless editor commands. Inspect selected export and transform handling. Run syntax and changelog checks locally. Hub owns linked tests and full builds.
