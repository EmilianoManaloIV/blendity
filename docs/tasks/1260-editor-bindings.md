# 1260: Shared editor bindings for settings and placement

- **Status:** in progress
- **Authorization:** Integration of approved tasks 006, 083, 085 and 086.
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** Scoped artist settings per ADR 0223.
- **Implementation:** Hub shared files. Independent tests and review.
- **PR:** Pending joined checks.

## Goal

Connect project choices to the editor at open and commit, and expose the modeling toolbar and placement targets.

## Scope

Use the settings store and project file helpers from 1161. Bind the commands and fields consumed by the modeling and placement owners. Leave legacy preferences intact.

## Likely files

src/editor/editor.h, editor.cpp and editor_commands.cpp

## Acceptance criteria

Changing project reloads its own placement option. Corrupt data or a stale write preserves existing files and reports failure. Reset restores inherited behavior. Placement target switches and the toolbar compile against the same Editor.

## Tests and checks to run

Compile joined editor units and run project round-trip and stale write tests. Verify settings after restart and exercise all placement modes in the joined editor.

## Risks and edge cases

Keep user settings apart from project settings. Preserve unsupported values on disk. Test inaccessible storage and switching project paths.

## Documentation to update

changelog.d/1260-editor-bindings.md and artist settings guide.

## Outcome

Pending joined tests.
Independent tests passed 28 isolated assertions. Unavailable settings now warn on query. Review found the separate Modeling window still needs the target buttons. Tracked with 1241 before joined acceptance.
