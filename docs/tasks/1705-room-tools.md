# 1705: Restore Room tool clicks and opening lessons

- **Status:** in review
- **Authorization:** Owner requested release failure repairs. The Hub approved notice handling and an explicit new Blockout option for the room command.
- **Requirements:** R-03 and R-07, existing Room tool, Learn, undo and input behavior
- **Decisions:** Existing Room tool, opening clearance and notice behavior, no new architecture
- **Implementation:** Implementer, Hub owns native builds and verification
- **PR:** #557

## Goal
Keep outline clicks available after an incomplete outline. Let window and door lessons start in their own Blockout when repeated.

## Scope
- In: Room tool click handling, a new room target option for the lesson setup and command tests.
- Out: geometry changes, snap choices, opening clearance changes and alterations to previous tests.

## Likely files
| Owner | Files |
|---|---|
| Implementer | `src/editor/blockout_tool.cpp`, `src/editor/blockout_editor.cpp`, `src/editor/toasts.cpp`, `src/editor/lessons.cpp`, `tests/test_blockout.cpp`, this spec and `changelog.d/1705-room-tools.md` |
| Hub | Native builds and combined verification |

## Acceptance criteria
1. Existing Polyline invalid input and both style lesson tests pass unchanged.
2. Non-actionable notices leave the next Room click available. Keep Fix buttons and ordinary notice actions.
3. The explicit `blockout draw room new` form creates a separate Blockout with one undo step. A rejected footprint leaves no orphan. The default surface and selection behavior remains available.

## Tests and checks to run
Run the 1705 filter, the original Polyline and opening lesson tests, including the east-wall door check, and the affected groups on the joined builds. Check CI and the editor group. Geometry stress is inapplicable because the change only routes clicks and targets.

## Risks and edge cases
Check a warning under the cursor after leaving and restarting the outline tool. Repeated lessons need independent Blockouts even when the previous room has a door or window. Place the prior example aside to avoid intersecting its walls.

## Documentation to update
The two Learn lessons, the console help for `blockout draw room new` and `changelog.d/1705-room-tools.md`.

## Outcome
CI job 164361935031 failed six Polyline assertions and the two repeated style lessons. The Hub reproduced all three in `C:/bdwork/audit1650/before1705.log`. The instrumented mouse trace in `C:/bdwork/audit1650/probe1705.log` showed a stale warning covering the first corner at (656, 483). The click opened the Console and the footprint lost its first point. The lesson log reported no clear space on an already occupied wall when the original command reused the same Blockout. The updated lessons explicitly start a separate Blockout. The original tests remain unchanged. The combined Room and decal checks passed on Windows Full (688) and Linux (709), including optimized Linux UV arithmetic.

Independent review approved the combined changes. See C:/bdwork/win1707.log and C:/bdwork/audit1650/test1707.log. Hosted CI remains pending.
