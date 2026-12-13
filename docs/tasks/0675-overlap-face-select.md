# 0675: Select the overlap results from Face Mode

- **Status:** in review
- **Authorization:** The owner approved task 0675 in the Blendity Hub on 2026-12-03.
- **Requirements:** R-05, R-07, Q-04.
- **Decisions:** Preserve ADR 0040's exact overlap results and immediate explicit tools.
- **Implementation:** Editor implementer, independent test engineer and code reviewer. The Hub coordinates shared `zfight.cpp` ownership with task 0669.
- **PR:** Pending. Targets main.

## Goal

Select Overlaps in Face Mode should switch to Vertex Mode and select the reported overlap endpoints. The previously selected faces should not replace the overlap selection.

## Scope

- In: The Console `overlaps select` and the overlap panel action that calls the same selector. Preserve the existing result count and the rule for selecting the shorter overlapping edge.
- Out: General selection conversion, new tools, overlap pair detection, Merge, and automatic check scheduling.

## Likely files

- `src/editor/zfight.cpp` in `Editor::overlap_select`.
- `tests/test_modeling.cpp` in the new round's group and `changelog.d/0675-overlap-face-select.md`.

## Acceptance criteria

1. From Face Mode with unrelated faces selected, select exact overlap results through the editor. Verify the active mode, the complete selected vertex set, the cleared face selection, and the reported count. Exercise both overlapping vertex pairs and shorter overlapping edges.
2. Preserve the Vertex and Edge Mode routes. Include an empty result and selection while an automatic check is pending. The explicit command must return with the current exact selection in these cases.
3. Exercise the shared panel route and keep geometry, Undo history, and the overlap pair results unchanged by selection.

## Tests and checks to run

- Reproduce against the released selector, then run the focused modeling regression and the modeling and editor groups on Windows and Linux with the project build variants. Run the full hosted suite.
- Run the editor stress section and verify that its problem and overlap counts stay at the reference levels.

## Risks and edge cases

- Face-to-Vertex conversion copies the previous face selection into the vertex bits. Applying overlap results before conversion overwrites them.
- The shorter-edge rule selects an edge that lies on its counterpart. Avoid selecting endpoints from the enclosing edge solely because the input was in Face Mode.

## Documentation to update

- Add the round fragment and the usability correction. Record the reproduction, independent review and exact verification here.

## Outcome

The task 0669 Windows regression extruded in Face Mode and immediately ran `overlaps select`. The overlap pair result matched the independent reference, but four checks on the expected selected endpoints failed. The baseline selector writes vertex bits and then calls `set_edit_element(Vertex)`, which overwrites them from the old face selection. [Overlap selector](../../src/editor/zfight.cpp) · [Selection conversion](../../src/editor/scene_view.cpp) · [Task 0669](0669-overlap-edit-tail.md) · [ADR 0040](../decisions/0040-overlap-check-reused-local-background.md)

The initial WSL run detected an Undo step belonging to fixture creation. The setup now lands that step before entering Edit Mode, and the checks compare exact geometry and Undo history separately. The corrected stock test on WSL fails only on the selected vertex set. The candidate passes all 70 focused checks and all 32,989 modeling checks on both WSL and dependency-free Windows. They include the real panel button and an automatic check pending before Select. Dependency-free Windows passed 4,469 editor checks, and standalone WSL passed 4,447. The optional-library Windows app and tests on the task 0669 stack passed both rounds' focused groups, 35,369 modeling checks, and 4,484 editor checks. The exact PR #521 WSL stack passed 57 scheduling, 70 selection, 33,046 modeling, and 4,447 editor checks. Independent review verified the byte-for-byte fixture integration and the endpoint selection rule. The paired Linux quick editor stress runs both completed 1,500 fuzzed frames and 2,674 events with six final objects, zero crashes, zero stale pictures, and zero missed changes. This stress report does not count overlap pairs or geometry problems. The focused fixtures verified the exact overlap pairs and unchanged geometry.
