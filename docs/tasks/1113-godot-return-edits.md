# 1113: Godot return edits

- **Status:** approved for dispatch
- **Authorization:** owner 1.2.5 plan and Hub brief 1113
- **Requirements:** R-06 scene identity, Q-03 through Q-06 tests, bounded work and Undo. R-05, R-10 and R-11 rendering, filters and baking unchanged.
- **Decisions:** ADR 0217 (1069), ADR 0123
- **Implementation:** Godot adapter
- **PR:** Hub integration

## Goal
Explicitly propose an edited local transform, hierarchy or material reference for review from an owned Godot node.

## Scope
One staged field per proposal in negotiated sessions. The editor retains its own scene edits. Undo controls staging. 1107 owns session and identity lookup, 1082 owns approval and field validation. No scene writes or legacy traffic.

## Likely files
bridges/godot/addons/blendity_livelink/return_edits.gd and tools/ll125/tests/1113/

## Acceptance criteria
1. Rename and reparent retain target identity and include the current parent key.
2. Concurrent material revision changes invalidate dispatch. Transform changes use their own base.
3. Replacement at the same path, owner drift and disabled sessions fail closed. Undo and redo cannot send or restore obsolete proposals.
4. Preserve scripts, inherited scenes and local overrides.

## Tests and checks to run
Isolated Godot fixture via Hub slot, independent testing then review. Joined transport, editor history, reconnect, cross-platform suites and responsiveness remain Hub checks.

## Risks and edge cases
Never infer identity from paths. Revalidate a trusted live binding, instance and payload before sending. Drop staging on reconnect.

## Documentation to update
changelog.d/1113-godot-return-edits.md

## Outcome
Static checks and independent review completed. Hub return tracks engine and joined checks.
