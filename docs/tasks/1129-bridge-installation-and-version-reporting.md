# 1129: Bridge installation and version reporting

- **Status:** approved for dispatch
- **Authorization:** owner-approved 1.2.5 plan, dispatch 1129 at 439a18a3
- **Requirements:** R-01, R-06, R-07, Q-03 through Q-06
- **Decisions:** ADR 0086, 0123, 0134
- **Implementation:** implementer
- **PR:** Hub integration

## Goal
Inspect an explicitly selected project or Blender extension before changing its bridge. Keep a recoverable copy when updating.

## Scope
- In scope are the Live Link window and console (R-01/07), four native package formats (R-06), engine gates, version and file differences, backup and rollback (Q-05).
- Exclude automatic migrations, peer negotiation, engine upgrades and scene edits.

## Likely files
- src/editor/livelink_install.cpp and src/editor/ll125/ll125_installer.{h,cpp}
- tests/ll125/test_1129.cpp

## Acceptance criteria
1. Preview reports missing, older, current or changed files without writes. Reject incompatible declared engines and ambiguous targets. Unknown versions are explicit.
2. Only explicit install changes a destination. Keep other projects and native files intact. Protect modified files and keep previous bridge and edited settings.
3. Restore after a partial failure. Repeat installation is stable. No startup changes.

## Tests and checks to run
- Q-03 isolated filesystem fixtures, existing Install a Bridge tests, joined Windows and Linux editor / Live Link groups and CI via Hub.
- Q-04/06 keep inspection off frame loops, Blender process on worker. Hub checks editor and responsiveness stress.

## Risks and edge cases
Legacy packages have no inventory. Avoid claiming older files are pristine. Handle links, missing settings, Unicode paths and interrupted writes.

## Documentation to update
changelog.d/1129-bridge-installation-and-version-reporting.md with README and architecture notes.

## Outcome
Static candidate checked on 439a18a3. The four manifests reported 1.2.4. A small Python rehearsal recovered a modified Unity source copy from the proposed backup layout and preserved a native file. Independent tester and reviewer rechecked rollback cleanup, Godot section and comment handling, and Unreal project ambiguity and unrelated plugin preservation. Fragment and whitespace checks passed. Native ll125_1129, existing Install a Bridge tests, editor, responsiveness, cross-platform and CI results await Hub integration. The rehearsal does not execute the C++ installer.
