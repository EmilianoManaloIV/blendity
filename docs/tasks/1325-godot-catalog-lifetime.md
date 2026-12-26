# 1325: Release Godot catalog test histories

- **Status:** in review
- **Authorization:** Hub assignment clean1325 under the approved 1.2.6 plan, following 1317.
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** None needed. Fixture ownership only.
- **Implementation:** clean1325 implementer with independent testing and review
- **PR:** Pending Hub integration

## Goal
End the native catalog suite cleanly. The 32c358e46 run passed 104 checks but leaked ten objects and two rendering instances.

## Scope
- In scope are the disposable Undo histories used by local removal and reverse confirmation and their detached walls.
- Exclude editor-owned histories, protocol changes, output filtering and live projects.

## Likely files
- `bridges/godot/project_catalog_test.gd`, FixtureUndo and case teardown.

## Acceptance criteria
1. Preserve all 104 checks, including Undo restoration and survival through reverse confirmation.
2. Release each fixture history and its detached wall after use, including early returns. Check their invalidation directly.
3. Hub rerun exits successfully with no leaked objects, RIDs, dependencies or allocator diagnostics in either stream.

## Tests and checks to run
- Compare fixture coverage against base and trace ownership through both production removal paths. Check fragment and whitespace.
- Hub runs project_catalog_test.gd headlessly on a disposable copy with verbose output. No geometry changes requiring stress tests.

## Risks and edge cases
Avoid double freeing a restored wall or destroying an Undo reference before the snapshot assertion. Exercise failures after removal without bypassing teardown.

## Documentation to update
- changelog.d/1325-godot-catalog-lifetime.md. No user-facing change.

## Outcome
Two native histories now have explicit teardown after each applicable case. Four additional checks expect 108 passing results. Independent static testing preserved all 58 prior check sites across eight cases and traced early returns through cleanup. Whitespace and 339 fragments passed. Hub native verification remains pending. See the clean1325 Hub return for the reviewed commit and evidence.
