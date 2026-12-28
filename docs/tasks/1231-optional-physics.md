# 1231: Optional physics

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 076 belongs to components.
- **Requirements:** R-01, R-03, Q-03 through Q-06
- **Decisions:** Apply existing ADRs. Record any new architectural decision before implementation.
- **Implementation:** components worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Separate Auto Collider setup, preview and applied shapes. Door rebuilds must respect removals. Test disabled shapes and distinct visibility controls.

## Scope

Plan 076 covers optional physics. Coordinate with 073 Component rules. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/components`, `src/editor/blockout_editor.cpp`, `tests/artist126/components`, `stress/artist126/components`, `tools/artist126/components_checks`. Hub also assigned src/editor/world_kit.cpp, tests/test_blockout_leaf.cpp and tests/test_blockout_parts.cpp. Opt existing fit and Play fixtures into Physics Door. Check independent applied and preview wire controls per ADR 0204. The approved optional physics brief supersedes implicit creation in ADR 0136.

## Acceptance criteria

1. Separate Auto Collider setup, preview and applied shapes. Door rebuilds must respect removals. Test disabled shapes and distinct visibility controls.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Use blockout_leaf_made and the existing Auto Colliders controller. Test new and upgraded leaves, independent removal, disabled and custom shapes, and preview visibility without physics changes. Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1231-optional-physics.md with the relevant guide changes under ADR 0123.

## Outcome

`Editor::blockout_leaf_made` leaves existing physics components and their properties alone. The Blockout parts test checks the exact new leaf defaults. The leaf fixtures opt in to Physics Door for collider fit, Play and thickness assertions. The resize regression checks custom and disabled collider properties, absent Rigidbody and Collider across separate rebuilds, a disabled body, and whether disabled shapes draw applied wires.

`Editor::draw_compound_tools` exposes Show Applied Colliders for an object with saved collision. `Editor::draw_colliders` keeps the single, `cc1` and `cc2` applied wire paths independent of the Basic and Advanced preview controls. Both toggles are editor state. Component enablement remains a separate action.

Windows Clang C++17 syntax checks passed with the Hub header overlay for both product and both Blockout test translation units. Final runtime verification of the Blockout fixtures and all visibility combinations, Windows and Linux suites, UI controls, independent review, and Learn integration remain for the joined candidate.

The shared acceptance suite in tests/artist126/components/a126_components_acceptance.cpp uses headless input to search the picker, cancel and confirm mixed choices, undo a preset and switch applied and pending wires independently. It requires the joined Inspector patch.
