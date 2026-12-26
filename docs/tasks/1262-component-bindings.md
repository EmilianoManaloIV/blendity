# 1262: Connect optional components and stable identity

- **Status:** in progress
- **Authorization:** Wiring approved 003, 005, 073–080
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** ADR 0212 for owner identity.
- **Implementation:** Hub inspector integration
- **PR:** Pending joined verification

## Goal

Connect optional component guards, collider timing and identity preservation to existing editor operations.

## Scope

Use the producers from identity, components and physics. Retain legacy data, keep managed triggers locked, and use a fresh material token for independent copies.

## Likely files

src/editor/editor.cpp, editor.h, panels.cpp, scatter.cpp, material_assets.cpp and src/scene/scene.cpp

## Acceptance criteria

No silent application on a mixed selection. Newly duplicated independent materials have distinct tokens. Undo cannot cause an already transferred owner number to be reused. Collider timing persists when saved.

## Tests and checks to run

Check the joined units with Clang. Exercise the Inspector, Undo, independent copies, save and reopen with joined tests.

## Risks and edge cases

Distinguish transient copies and duplicates. Check editing in Play mode, protected triggers and changed selection.

## Documentation to update

changelog.d/1262-component-bindings.md

## Outcome

Awaiting joined verification.
Include project_home.cpp to retain IDs in checkpoints. Seven units passed isolated Clang syntax checks. Test review found the timing menu had inherited the shape tooltip. Moved the menu below the shape help and added its own explanation.
Independent review confirmed managed triggers cannot be reset or removed via the Inspector, setup follows the redirected selection, and a basic collider preview keeps its controls. Updated panels.cpp and scene.cpp passed Clang with overlays. Existing interactive tests are tracked separately under 1263.
