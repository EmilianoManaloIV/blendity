# 1239: Command search

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 084 belongs to modeling.
- **Requirements:** R-01, R-02, R-07, Q-03 through Q-06
- **Decisions:** Apply existing ADRs. Record any new architectural decision before implementation.
- **Implementation:** modeling worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Index commands, synonyms and shortcuts. Put less common operations in collapsible categories. Verify keyboard discovery and explain disabled commands.

## Scope

Plan 084 covers command search. Coordinate with 081 Interface system. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/command_palette.cpp`, `src/editor/tools_window.cpp`, and `tests/artist126/modeling/a126_modeling_search_test.cpp`.

## Acceptance criteria

1. Index commands, synonyms and shortcuts. Put less common operations in collapsible categories. Verify keyboard discovery and explain disabled commands.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1239-command-search.md with the relevant guide changes under ADR 0123.

## Outcome

Record the revision, checks, reviewer and outstanding limitations before handoff.

## Dispatch detail

Follow ADRs 0060, 0123 and 0145. Extend src/editor/command_palette.cpp and owned helpers using the current registry, user actions and actual keymap. Preserve existing name ranking, recent commands, per-layout favorites and availability. Test synonyms such as weld for merge, remapped shortcuts, disabled reasons, keyboard search/Enter, cancellation and category disclosure in tests/artist126/modeling/a126_modeling_*.cpp. Exercise both presets, keyboard/pointer, themes, Simple/Advanced, narrow and high DPI, layout reset on the joined build. See C:/blab/p126/samples/interface.md for 081.

Use ADR 0192 for availability checks. Cover the existing edit_op_table, including actions without default shortcuts, through existing edittool dispatch. Keep stable existing command names on collisions and query secondary bindings such as F3. This round owns src/editor/tools_window.cpp and replaces manual category headers in tools_window.cpp with native keyboard foldouts. Include a joined headless test for that path.

Also wire the three Editor placement switches under Snapping in tools_window.cpp exactly per C:/blab/p126/requests/placement.md (1241). Hub adds the three editor.h fields. Verify switch labels and independent toggles, leave placement logic to 086.

## Implementation evidence

- The catalogue keeps the existing shortcut and console command names. It uses `edit_op_table()` for edit tools and dispatches additional commands through `edittool`. Search reads all chords from the active keymap, including overrides and user actions. Named Loop Cut uses the selected edge.
- `Editor::palette_availability` reads the active edit mesh, selection, and current element mode. The palette evaluates this when drawing and again before running the selected command.
- `Editor::draw_tools_window` uses native foldouts while retaining the existing category state keys. The Snapping controls bind to the three Editor placement switches supplied by 1241.
- The focused headless fixtures cover Unity and Blender bindings, aliases, stale or missing prerequisites, Escape, Enter, Undo, keyboard category disclosure and independent placement switches. The global `test_a126_modeling()` in `tests/artist126/modeling/a126_modeling_toolbar_test.cpp` calls `test_a126_modeling_search()`. Joined Windows and Linux runs and the visual matrix remain pending.
Verify a pinned Tris to Quads (outside the suggested set) after leaving Edit Mode. The shared availability query must disable it in the toolbar and prevent dispatch.

Review correction. Enforce inexpensive mandatory selection prerequisites from scene_view.cpp for the newly searchable edit operators, including Collapse, vertex deformations and paired triangles. Reject without closing or updating command history. Preserve operations valid on empty input. Verify disabled and enabled pin transitions.

The correction fixture checks missing edges and vertices, quad-only input to Tris to Quads, and successful Recalculate Normals with an empty selection. The Tris to Quads pin fixture checks the transition from selected quads to selected triangles and then back to Object Mode. Topological checks such as whether the triangles form a valid quad remain in the operator.
In Face mode, Bridge requires at least two selected live faces. The refusal fixture selects a single face and verifies unchanged history and Undo. The Edge mode route remains available for selected loops, and the operator checks region topology.
