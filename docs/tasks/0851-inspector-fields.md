# 0851: Inspector field search, resets and numeric edits

- **Status:** in review
- **Authorization:** Owner-approved Inspector and numeric controls assignment through the Hub
- **Requirements:** R-01, R-07, Q-03, Q-04, Q-05
- **Decisions:** ADR 0123, ADR 0145. Reuse the existing Inspector and number evaluator.
- **Implementation:** Assigned Inspector worker, joined builds and independent verification through the Hub
- **PR:** Pending Hub integration

## Goal
Find an object's properties without losing section preferences, restore a known default and adjust a number precisely or cancel the adjustment.

## Scope
- In scope are the object Inspector's Transform and ordinary reflected components, unit-aware local transform entry, mixed object editing, existing precision controls and Escape.
- Exclude asset browser search, custom tool panels, modifier stack actions, new unit preferences and changes to scene storage.

## Likely files
- src/editor/panels.cpp, ui.cpp and ui.h for Inspector, reflection and number fields
- src/editor/editor.h and editor_windows.cpp for per-window state if coordinated
- tests/test_editor.cpp and focused numeric tests
- changelog.d/0851-inspector-fields.md

## Acceptance criteria
1. Case-insensitive search matches transform fields and component properties, including properties beyond the Essentials limit. Clearing restores prior folds.
2. Reset only properties with known construction defaults. Respect the Inspector's pinned object and the selection.
3. Continue arithmetic, relative expressions and per-object evaluation. Local Position accepts lengths and Rotation accepts angles. Refuse incompatible units or invalid expressions. Preserve field bounds and the existing division-by-zero convention.
4. Alt permits fine movement and Shift faster movement. Escape cancels numeric input without changing the scene, Undo, Redo or recorded animation. Mixed-value edits must preserve unaffected coordinates and one Undo restores completed changes.
5. Keep the normal Inspector layout stable with search closed.

## Tests and checks to run
Use real widget events through the headless editor and focused parser tests. Ask the Hub to run editor and modeling on Windows and Linux, the HCI and tool reach audits and CI. No geometry operation is changed.

## Risks and edge cases
Pinned and secondary windows, folded properties, a typed value matching the active object, heterogeneous selections, popup lifetime, bounds, invalid input and keyboard focus. Do not change the established expression grammar outside unit-aware fields.

## Documentation to update
Add a round fragment, README feature note, usage guidance and focused references.

## Outcome
Prior behavior audited in src/editor/panels.cpp (InspectorReflector::field_menu, inspector_fold_all, draw_inspector and ApplyEditReflector), src/editor/ui.cpp (Calc, Context::scrub and float_field) and src/editor/editor.cpp (commit_undo). Materials and texture layers already use field-specific defaults. Object components have whole-component reset. Existing scrubs use Alt for quarter speed and Shift for four times speed. tests/test_modeling.cpp pins arithmetic, relative input, L and R and the zero-division convention.

### Using the Inspector

1. Select an object. In the Transform section's menu choose **Find Properties**. Type part of the component name to see its reflected fields, or part of a property name to see matching rows. Search opens the view into folded groups and past the Essentials limit. Clear restores the usual sections. The text is local to this window and lasts only for the session.
2. Right-click a supported property label and choose **Reset to Default**. Resetting a transform property resets all three axes of that row. Component fields use the registered component's construction values. Asset references, custom buttons and text have no automatic reset. Menus for the whole component and modifier stack retain their existing behavior.
3. Click a number to type. In Position, use m, cm, mm, ft or in after a number. For instance, `+=25cm` moves each selected object's local coordinate by 0.25. In Rotation, use deg or rad. Type `1rad + 30deg` or use the existing `deg(pi/2)` expression. Bare numbers stay in local metres or degrees. The suffix applies to the numeric literal immediately before it. These are conversions, not dimensional analysis. Scale has no implicit units.
4. Drag a number or its axis label. Alt gives quarter speed and Shift gives four times the normal speed. Escape cancels. Transform and reflected component number drags preview in the field and apply on release. Pin limits edits to the pinned object. Undo restores the completed edit.

### Implementation and evidence

Reused the [number expression evaluator](../../src/editor/ui.cpp), [component registry](../../src/scene/scene.cpp), [field reset and selection replay](../../src/editor/panels.cpp) and [editor Undo boundary](../../src/editor/editor.cpp). The [UI context](../../src/editor/ui.h) follows its window, so the search needs no new editor state or preference file. Search intentionally excludes separately drawn editing tools, modifier panels and material assets. Reflected controls still respect their component's visibility rules.

The five new [editor tests](../../tests/test_editor.cpp) use the selector `Inspector (0851)`. The [existing evaluator tests](../../tests/test_modeling.cpp) remain regression controls. The Hub owns native compilation, execution and independent review. No build or editor launch was performed in this task checkout.

### Joined verification

A single-object scrub could affect Undo before release. The corrected tests/test_editor.cpp Light case exercises cancellation, recording, Redo and a completed change. The five Inspector cases passed.

Independent source review approved the corrected changes. See [0849](0849-personal-guidance.md#joined-verification) for the platform totals, test order and stress results.

### PR #547 lighting regression

Run 50613752919 reported the same round 455 assertion in Windows, Linux, macOS and Linux sanitizer shard 1. Transform now records both its Position label and field. Require both exact keys and continue rejecting other Position entries and the first probe field.

On Windows the original light probe group test failed one of ten checks. The corrected test passed all eleven and the five Inspector (0851) cases passed all 59 checks. Independent review confirmed the two recorded keys against src/editor/panels.cpp. Hosted verification remains pending.
