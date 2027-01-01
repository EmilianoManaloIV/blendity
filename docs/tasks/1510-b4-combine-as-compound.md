# 1510: Combine as Compound

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task B4 for local implementation
- **Requirements:** Q-03
- **Decisions:** reuse ADR 0129 hierarchy and ADR 0206 material inheritance
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Combine as Compound as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for B4 is the behavior below. Dependencies include C2.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/scene/blockout_compound.h and .cpp, src/editor/blockout_join.cpp and tests/test_blockout_compound.cpp. Hub owns registration. Shared patch includes the Learn addition. Hub approved integration of B4/B5/B6 Inspector and commands including shared editor.h, editor.cpp, panels.cpp and blockout_editor.cpp in B4-wiring.patch. B5 and B6 own their scene implementations.

## Acceptance criteria
1. Select two rooms and a hall. Retain each part and inherited materials. Adjacent unselected pieces stay untouched. Undo restores parents.
2. Preserve existing project data and unaffected behavior. Keep owner and piece IDs, transforms, geometry and inherited assignments using an ordinary transform group. C2 identities remain attached to their existing owners.
3. Expose blockout join --compound in Object Mode. Resolve only explicit whole Blockouts, including complete piece selections. Reject stale IDs, subsets, baked or nested owners and fewer than two distinct owners before mutation. Leave ordinary Join available.

4. Offer Compound, Boolean Union and Smart Combine in the multi-selection Inspector. Run union on a worker, validate on landing, and support blockout wait. Smart Combine previews individual contacts, keeps warnings read-only and permits independent choices, materials and opening dimensions. Cancel and failures leave source data and undo unchanged. Each successful mode selects its result and undoes as one edit.
5. Use B5 blockout_union_prepare/build/apply and B6 blockout_preview_intersections/blockout_smart_combine. Reject stale scene and selection. Check headless command dispatch, refusal and undo in the joined build.

## Tests and checks to run
Run tests_blockout_compound with editor and blockout_join in scratch. Check mixed parents with scale and rotation, repeated calls and refusal without mutation. Run affected groups and relevant stress sections under hub coordination.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1510-b4-combine-as-compound.md

## Outcome
Local candidate on 5e67f8624. Editor::blockout_join_command calls blockout_compound through the explicit --compound option. Whole owners keep their original components, with local transform frames for differing parents. See tests/test_blockout_compound.cpp for the headless fixture and invalid selection cases.

Static checks passed with git diff --check and py tools/dev/changelog.py check. Hub registration, native execution, independent verification and review remain pending. No geometry kernel changes.

Hub-approved integration follow-up on 5e67f8624. Editor::draw_blockout_combine, blockout_combine_command, blockout_union_poll and blockout_combined connect B5/B6 per their API receipts. The shared patch B4-wiring.patch adds Inspector dispatch, editor state, landing, wait and Learn. tests_blockout_compound includes Smart Combine Inspector and Union worker cases. git diff --check, git apply --check --cached and reverse checks, the 471-fragment audit and in-memory context checks after B2 and B3 passed. No native build or test execution under the hub restriction. Joined runtime verification, registration and review are pending.
