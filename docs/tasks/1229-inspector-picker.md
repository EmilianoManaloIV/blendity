# 1229: Inspector picker

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 074 belongs to components.
- **Requirements:** R-01, R-03, Q-03 through Q-06
- **Decisions:** Apply existing ADRs. Record any new architectural decision before implementation.
- **Implementation:** components worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Hide empty stacks. Add searchable components, presets and unobtrusive suggestions. Ensure Add, Copy and Undo enforce the same compatibility rules.

## Scope

Plan 074 covers inspector picker. Coordinate with 073 Component rules. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/components`, `src/editor/blockout_editor.cpp`, `tests/artist126/components`, `stress/artist126/components`, `tools/artist126/components_checks`. Use only the relevant subset.

## Acceptance criteria

1. Hide empty stacks. Add searchable components, presets and unobtrusive suggestions. Ensure Add, Copy and Undo enforce the same compatibility rules.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Use the existing Inspector search and registry. Check Physics Door, empty stacks, incompatible paste and undo. Supply shared panels and editor hunks to Hub. Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1229-inspector-picker.md with the relevant guide changes under ADR 0123.

## Outcome

Record the revision, checks, reviewer and outstanding limitations before handoff.


The picker adds the searchable Physics Door and Auto Colliders choices alongside the registered
components. Physics Door validates a door leaf's mesh and adds a fitted Box Collider and a
kinematic Rigidbody with gravity disabled in one preset. Auto Colliders opens its setup and
uses the existing preview and Apply path. The legacy Retro Console Filter command can still
append an effect to a camera's filter stack.

The picker helper and focused tests in tests/artist126/components/a126_components_picker_tests.cpp
passed Windows Clang C++17 syntax checks. The fixture covers search order, locked and incompatible
targets, non-mutating Auto Colliders, the fitted box and body, corrupt and stale meshes, legacy
collider preservation, and the camera alias. Runtime tests, Inspector layout, Undo and the joined
Windows and Linux checks are pending integration.
