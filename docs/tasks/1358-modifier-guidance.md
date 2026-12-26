# 1358: Inspector modifier guidance with optional stacks

- **Status:** in review
- **Authorization:** Hub assignment block1358 under the approved 1.2.6 plan, hosted failures at tests/test_blockout.cpp lines 27462 and 27465.
- **Requirements:** R-01, R-02, U-03
- **Decisions:** ADR 0192, existing action availability
- **Implementation:** Hub integration worker block1358
- **PR:** [#556](https://github.com/EmilianoManaloIV/blendity/pull/556) pending Hub integration

## Goal
Keep the 0855 Inspector guidance regression meaningful when an ordinary mesh has no modifiers and the empty stack is hidden by design.

## Scope
Check the actual Inspector controls for the same apply operation across empty and populated states. Preserve every prerequisite and ownership check. Exclude placement geometry, runtime behavior and unrelated wiring.

## Likely files
- tests/test_blockout.cpp in tests_round855

## Acceptance criteria
1. The selected Cube starts without stack controls. Mesh Tools exposes Apply Modifiers with a reason directing the artist to add a modifier.
2. With a bevel, Apply All exists and explains disabled and shape key states. Enabling the bevel clears the refusal. The original modifier remains attached.

## Tests and checks to run
Inspect hosted failures, check the focused translation unit, changelog and diff, then obtain independent testing and review. Hub runs Modeling (0855) and component acceptance on joined binaries. Geometry stress does not apply to a UI regression test change.

## Risks and edge cases
A missing button must fail even when an empty reason is expected. Do not allow a fallback button to mask missing stack actions.

## Documentation to update
changelog.d/1358-modifier-guidance.md. No user behavior changes.

## Outcome
Hosted jobs 160528043745, 160529144341 and 160537619888 expected Apply All before any modifier. Round 1262 intentionally hides the empty stack. Mesh Tools and Apply All share apply_modifiers_availability in src/editor/panels.cpp. The regression now checks each surface in its intended state.

Windows Clang C++17 syntax, changelog and whitespace checks passed. Independent test_engineer reported five passing availability assertions with a minimal fixture. Independent code_reviewer approved with no findings. Hub still needs joined Modeling (0855) and component acceptance runs to confirm UI recording.
