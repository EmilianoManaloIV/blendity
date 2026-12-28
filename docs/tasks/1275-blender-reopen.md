# 1275: Exercise existing Blender reopen behavior with declared mesh data

- **Status:** integration
- **Authorization:** 055 and 096 compatibility
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** Preserve existing mesh and shape-key ownership.
- **Implementation:** Hub
- **PR:** Pending

## Goal

Keep the legacy reopen test meaningful with explicit shape and joint metadata.

## Scope

Adjust tools/ll125/tests/1116/blender_reopen.py to match the fixture data without manually duplicating Basis.

## Acceptance criteria

Blender saves the scene and a separate process reopens the file. All original UV, shape, mesh and local material assertions remain.

## Tests and checks to run

Run both phases with factory defaults in separate processes on a new temporary file.

## Risks and edge cases

Never use an original project. Check shape ownership and preserve local user data.

## Documentation to update

changelog.d/1275-blender-reopen.md

## Outcome

Pending native checks.
The one-local-slot case reproduced an invalid bounds check at cca8dd02. Both the original case and --all-slots passed separate write and read processes on Blender 5.2.2 with the 1276 receiver fix.
