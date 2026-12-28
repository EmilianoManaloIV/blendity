# 1242: Editor simplification

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 087 belongs to interface.
- **Requirements:** R-01, R-02, R-07, Q-03 through Q-06
- **Decisions:** Extend ADR 0027 workspace presentation and ADR 0123 documentation. Record any new architectural decision before implementation.
- **Implementation:** interface worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Apply common controls across materials, lighting, baking, Live Link, Git, Inspector, notifications and dialogs. Move explanations to tooltips and expandable details.

## Scope

Plan 087 covers editor simplification. Coordinate with 081 Interface system. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/interface`, `tests/artist126/interface`, `stress/artist126/interface`, `tools/artist126/interface_checks`. Use only the relevant subset.

## Acceptance criteria

1. Apply common controls across materials, lighting, baking, Live Link, Git, Inspector, notifications and dialogs. Move explanations to tooltips and expandable details.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

4. Implement and check a126_interface_panel. Render common actions with real editor UI calls and dispatch by stable IDs. Provide compact labels, tooltip and expandable help, critical reasons and recovery across the eight listed surfaces. Test collapsed and expanded states, cancellation and disabled activation.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1242-editor-simplification.md with the relevant guide changes under ADR 0123.

## Outcome

Implemented composable editor actions and customizable panel rendering in a126_interface_panel. Eight editor surface call sites are owned by Hub.

Focused Clang C++17 syntax check passed. The grouped Windows CPU run passed 335 checks across 1236, 1237 and 1242 using the proposed native focus patch. Independent review and joined acceptance remain with the integration handoff.
