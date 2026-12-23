# 0991: Select collider targets from Blockout pieces and groups

- **Status:** in review
- **Authorization:** Owner requested simple colliders for multiple selected Blockout components or groups. Hub assigned Inspector selection routing.
- **Requirements:** R-01, R-09
- **Decisions:** ADR 0129, 0202, 0204

## Goal
Let users select the completed Blockout meshes from selected pieces or hierarchy groups. Display the scope before changing selection.

## Scope
In src/editor/panels.cpp resolve each selected piece to the nearest owning Blockout. Walk active hierarchy folders to find results within a group. Retain explicitly selected ordinary meshes, deduplicate targets and avoid collecting ordinary child meshes. The existing single and batch controls handle the new selection. The Hub owns fitting and generation.

## Acceptance criteria
1. Multiple pieces sharing a root select it once. Nested groups and overlapping selections yield distinct roots. Include only deliberately selected non-Blockout meshes.
2. Explain that the whole result includes cuts. A single result leads to the single-object Inspector and multiple targets lead to batch. Pinned inspectors, Edit Mode and Play must not retarget the selection.
3. No automatic generation, geometry edits, component changes or Undo entries. Inactive subtrees and disabled roots do not produce implicit targets.

## Tests and checks to run
Exercise real Inspector buttons in tests/ac123/test_inspector.cpp for single, nested, mixed and inactive group selection. Check syntax, fragment applicability and whitespace. Hub runs integrated Inspector and editor suites.

## Risks and edge cases
Overlapping ancestors, groups inside a result, nested Blockouts, unowned pieces, baked hierarchies and explicitly selected unrelated meshes.

## Documentation to update
Add changelog.d/0991-blockout-collider-selection.md with usability entry.

## Outcome
WSL g++ C++17 syntax checks passed on panels.cpp and tests/ac123/test_inspector.cpp. Changelog and whitespace checks passed. Joined execution, review and CI remain with Hub.
