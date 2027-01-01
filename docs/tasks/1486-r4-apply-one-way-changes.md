# 1486: Apply one-way changes

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task R4 for local implementation. Hub approved additional R1-R7 editor intake, persistence and recovery integration on the same task. Hub approved repair of reviewer finding 1 for the joined candidate.
- **Requirements:** Q-03
- **Decisions:** ADR 0221 (scoped placement revisions)
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Apply one-way changes as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for R4 is the behavior below. Dependencies include C2-C4, R1-R3 and R5-R7.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/scene/reference_apply.h, src/scene/reference_apply.cpp and tests/test_reference_apply.cpp. Also src/editor/reference_session.h and .cpp, tests/test_reference_apply_session.cpp and a Hub-applied shared wiring patch. Hub owns registration and joined build.

## Acceptance criteria
1. Move, replace and reload the source. Update the same reference and reject stale revisions. No duplicate appears after reconnect.
2. Preserve existing project data and unaffected behavior. Use R1 placement identity, never a display name or mesh key.
3. Apply R2 geometry to a neutral Scene root. Preserve nested affine shape without mutating shared geometry.
4. Tag copies with an internal reference component for R5. R6 and R7 own deletion decisions and retention. Expose guarded detach and restore of confirmed placements without dropping their revision barrier.
5. Use C4 per placement. Reject conflicts and invalid payloads without advancing the watermark. Resume a trusted saved binding on scene reload.
6. Admit only a current negotiated paired link. Bind bounded chunk requests to its session and trusted project, branch and scene. Discard partial or stale responses on reconnect.
7. Evaluate R3 filters and R6 evidence. Use R7 policy and expose review, removal and recovery. Persist per-scene revision and recovery state and restore only matching marked objects.
8. Supply a narrow patch for editor intake, scene marker creation and lifecycle. Coordinate the existing return-line limits with A5-A8 (R4-protocol.md).
9. Guard Duplicate and Delete in src/editor/editor.cpp for selected subtrees containing a checkpointed reference. Keep scene IDs, selection and checkpoints intact, including after reload. Retain uncheckpointed R5 deletion and normal object operations. Exercise both keymaps and a second healthy placement through tests/test_reference_apply_session.cpp. Preserve U6 recovery wiring. In src/editor/reference_session.cpp, isolate already missing or ambiguous object bindings during live intake only. Retain their original checkpoint, disallow replacement, and keep closed-scene recovery strict.

## Tests and checks to run
Exercise tests_reference_apply and tests_reference_apply_session in scratch, including shared geometry, reconnect, stale or conflicting revisions, failed replacement and restored bindings. Run affected groups and relevant stress sections under hub coordination.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1486-r4-apply-one-way-changes.md

## Outcome
Local candidate on 5e67f8624. src/scene/reference_apply.cpp uses Scene::create/find, R2 Geometry and C4 RevisionJournal. The internal Marker follows scene clones. The initial handoff required Hub marker wiring. The integration patch now restores the internal Marker only during scene loading and hides it in the Inspector. Session::poll reserves a durable revision with the existing provider, decodes R2 geometry off the editor thread and computes the content ID locally.

tests/test_reference_apply.cpp covers move, replacement, clone and text reload, replay, stale and failed delivery, shared geometry, child safety and deletion recovery. Scene text tests require R4-wiring.patch. No build or native test slot assigned. Independent verification, editor checks and review pending on the joined candidate. No mesh operator changed. py tools/dev/changelog.py check passed locally (471 fragments).

Integration on the same base (Hub approval). src/editor/reference_session.cpp Session::poll/receive bind each pull to a paired connection and current revision scope. State::apply evaluates R3 metadata and R6 evidence before calling R4 or R7. State::load/save serialize scoped records with scene text. Session::draw and command expose reference filters and deletion actions. reference_session::visit accepts U6's pinned recovery visitor. See C:/blab/p127/returns/R4-protocol.md and R4-wiring.patch.

Static verification passed with git apply --check --whitespace=error for the shared patch and separate Live Link patch checks on R5 and L1. A Python sizing check round-tripped seven document lengths through 8 MiB. Largest sampled line was 2,997 bytes. tests/test_reference_apply_session.cpp adds three unexecuted cases for current binding, grant boundaries, reload, stale revisions, filters, partial inventory, confirmed removal and recovery.

The Hub must apply the patch, join dependencies, register the source and both test groups, bind the closed-scene U6 visitor and coordinate the adapter poll responders and explicit deletion evidence. No native, compile or stress runs per Hub direction. Only existing sync126 pairing and session checks establish the sender's authority. No independent authentication mechanism was introduced.

Reviewer finding 1 repair against the joined candidate. Editor::duplicate_selected and delete_selected check selected subtrees before copying, recording roots or destroying objects. State::load(true) preserves unresolved placement records for live polling only. The U6 visitor retains strict loading. tests_reference_apply_session adds two regressions for Unity and Blender shortcuts, ordinary controls, sibling updates after reload and damaged older scenes. The patch is checked with git apply --check --whitespace=error against the candidate. Build and execution remain with the Hub.
