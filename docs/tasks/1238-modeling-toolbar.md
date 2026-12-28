# 1238: Modeling toolbar

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 083 belongs to modeling.
- **Requirements:** R-01, R-02, R-07, Q-03 through Q-06
- **Decisions:** Apply existing ADRs. Record any new architectural decision before implementation.
- **Implementation:** modeling worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Show actions appropriate to objects, vertices, edges, faces and N-gons. Keep pinned tools accessible when selection changes.

## Scope

Plan 083 covers modeling toolbar. Coordinate with 081 Interface system. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/modeling`, `src/editor/command_palette.cpp`, `tests/artist126/modeling`, `stress/artist126/modeling`, `tools/artist126/modeling_checks`. Use only the relevant subset.

## Acceptance criteria

1. Show actions appropriate to objects, vertices, edges, faces and N-gons. Keep pinned tools accessible when selection changes.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1238-modeling-toolbar.md with the relevant guide changes under ADR 0123.

## Outcome

Record the revision, checks, reviewer and outstanding limitations before handoff.

## Dispatch detail

Follow ADRs 0060, 0123 and 0145. Implement Editor::draw_modeling_toolbar(ui::Layout &lay) in src/editor/artist126/modeling/a126_modeling_toolbar.cpp with focused helpers as needed. The Hub adds the member declaration. The toolbar calls it before caching object pointers. Use existing actions, workspace favorites, disabled explanations and native controls. Avoid stale selection or palette pointers after clicks. Test no selection, object, vertex, edge, face, selected pentagon and stale indices, pin retention and unavailable actions in tests/artist126/modeling/a126_modeling_*.cpp. Joined matrix includes both keymaps, Simple and Advanced, themes, narrow and high DPI, layout reset and keyboard/pointer. See C:/blab/p126/samples/interface.md for 081.

Hub ownership expansion. Add the toolbar call to src/editor/tools_window.cpp immediately after lay.row_h = u.row_h() in draw_tools_window. The Hub owns only the declaration in editor.h.


## Candidate evidence

- Wired the native toolbar to Modeling Tools and the existing action catalogue and workspace favorites. Operations are resolved and checked again after drawing. Loop Cut uses the selected edge so it works from the toolbar.
- The focused fixture checks no selection, object, vertex, edge and face actions, pins a pentagon's Triangulate command, blocks its activation in Vertex mode, and triangulates the same face through the pin in Face mode.
- Windows Clang syntax checks used the Hub declaration overlay. The standalone toolbar selection smoke passed nine assertions. The shared documentation fragment check passed.
- Independent review and joined Windows and Linux editor runs, including the UI matrix, remain pending.

Review correction. Protect suggested and pinned Create Cube at draw and dispatch during Play and view-only mode, and verify refusal leaves Undo untouched. The companion 1239 shared palette_availability is an explicit integration dependency for pinned operations outside the toolbar suggestions (e.g. Tris to Quads). Test that case with 1239.
