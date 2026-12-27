# 1434: Auto Colliders Learn instructions

- **Status:** in review
- **Authorization:** Hub assignment 1434 under the approved 1.2.6 plan.
- **Requirements:** R-09
- **Decisions:** none needed
- **Implementation:** project implementer
- **PR:** Hub integration pending

## Goal
Help artists choose the right collision action and recognize when it saves a fit.

## Scope
Correct the Keep a doorway open lesson in src/editor/lessons.cpp. Add focused text coverage in tests/artist126/guides and a changelog fragment. Hub owns guide 1433 and native checks. No changes to controller behavior or other lessons.

## Acceptance criteria
1. Start with one eligible static mesh outside Play and Edit Mode. Identify Add Component > Auto Colliders, Advanced Preview, Architecture, Generate Preview and the exact Collision only view. Retain the pending clearance and apply steps.
2. Explain that Auto Fit Collision immediately applies a fit for an eligible single mesh. Distinguish basic Preview Colliders from this action and batch selection.
3. For several meshes explain Preview Selected Objects, checking ready rows, Apply Checked Objects and Cancel Batch. Align labels with the Inspector and staged 1433 guidance.
4. Preserve Learn section boundaries and unrelated assertions.

## Tests and checks to run
Inspect relevant existing assertions. Run focused CPU lesson checks, guide tests, changelog validation and git diff --check. Hub handles native Learn and Inspector verification.

## Risks and edge cases
An existing compound may show Replace Compound. Advanced saved Manual timing uses Regenerate. Avoid promising availability for ineligible objects or assuming a preview commits a change.

## Documentation to update
The in-app Learn text and changelog.d/1434-auto-colliders-learn.md.

## Outcome
The lesson separates immediate fitting, basic preview and multi-object review. The Inspector labels come from world_kit.cpp and ac123/inspector.cpp. The test engineer ran 15 guide tests, including five new lesson checks. Four of those five failed on the old text. The five staged 1433 Auto Colliders guide checks also passed with this lesson in scratch. No native runs here. Hub retains Learn rendering and Inspector checks.
