# 1228: Component rules

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 073 belongs to components.
- **Requirements:** R-01, R-03, Q-03 through Q-06
- **Decisions:** ADR 0204 keeps collision components explicit and existing scene data readable. ADR 0150 keeps repeated opening parts owned by the original.
- **Implementation:** components worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Inventory required dependencies for each object type. Preserve existing scenes and keep unconfigured objects free of optional components.

## Scope

Plan 073 covers component rules. Coordinate with 006 Settings. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/components`, `src/editor/blockout_editor.cpp`, `tests/artist126/components`, `stress/artist126/components`, `tools/artist126/components_checks`. Use only the relevant subset.

## Acceptance criteria

1. Inventory required dependencies for each object type. Preserve existing scenes and keep unconfigured objects free of optional components.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Check registry dependencies and existing scene objects without migration. Exercise missing mesh, duplicate, locked and allowed cases in a126_components_tests.cpp. Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1228-component-rules.md with the relevant guide changes under ADR 0123.

## Outcome

Record the revision, checks, reviewer and outstanding limitations before handoff.


## Dependency inventory

| Target or action | Prerequisite or behavior |
| --- | --- |
| Any registered native component | Writable target. Unique components refuse a second instance. Existing scene load and Undo use their current restoration paths. |
| Mesh Renderer | Mesh Filter is required and supplied when explicitly adding or copying a renderer to an object without one. |
| Mesh modifiers and mesh-specific rendering effects | Existing mesh. Supported Blockout operands and Array, Curve and Mirror on stand-alone lights use their own stacks. Repeated opening part stacks follow the original. |
| Procedural Shape or Blockout root | The existing update path supplies the required Mesh Filter and Mesh Renderer. |
| Blockout piece | A Blockout ancestor. Managed leaf and baked records are produced by their owning tools. |
| Strokes | A Mesh Filter to hold the generated geometry. |
| Camera Filters | A Camera. |
| IK Constraint or Spring Bone | A Bone. |
| Collider | Primitive shapes can stand alone. Convex and Mesh need a mesh. An installed Auto Collider conflicts with a newly added single Collider. |
| Rigidbody | No collider required for motion. An active static compound needs refitting or removal to add motion. |
| Auto Colliders | Use the fit and preview controller to apply owner-specific collision geometry. Generic component Add and Paste leave the controller in charge. |
| Other registered types | No extra object dependency for creation. Component-specific field binding remains in the owning tools. |

The compatibility API lives in src/editor/artist126/components/a126_components_rules.h and implements the same checks during mutation. A preset may supply its required components together. The picker and mixed-selection rounds own the editor call sites and Undo transaction.

Windows Clang C++17 syntax checks passed for a126_components_rules.cpp and a126_components_tests.cpp. The latter reported warnings from existing shared headers. The focused suite, joined editor, and Windows and Linux runtime acceptance remain pending.
