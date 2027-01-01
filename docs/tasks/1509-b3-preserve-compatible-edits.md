# 1509: Preserve compatible edits

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task B3 for local implementation
- **Requirements:** Q-01, B-01, B-02, B-03
- **Decisions:** ADR 0128 and 0129 (existing face origins and worker landing)
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Preserve compatible edits as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for B3 is the behavior below. Dependencies include B2.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/scene/blockout_reapply.h and .cpp, tests/test_blockout_reapply.cpp. Hub owns BlockoutState storage, conversion and landing hooks, undo, Inspector, console, Learn and registration. B2 owns pair identity.

## Acceptance criteria
1. Resize a room with a manually beveled frame. Reapply edits only with a reliable face match. Preview conflicts and keep the old result if canceled.
2. Preserve artist topology and layers on compatible axis-aligned resizing. Require a bijection of oriented generated face loops with piece and side provenance. Reject ambiguous or missing origins and unsafe displacement. Keep the accepted baseline through cancellation. Only explicit approval of a current preview may discard edits.
3. Preserve existing project data and unaffected behavior. No file format changes. A missing baseline requires review.
4. Review repairs 3 and 4 (Hub approved). Reject nonempty partial builds before conversion, preview or approval. On approval preserve the artist override for retained source materials and map new materials into independent slots. Check undo, scene reload and refusal without mutation.

## Tests and checks to run
Use blockout::build and meshops::bevel_edges on a room opening in scratch. Check a second resize, changed identity, cancellation, stale approval and explicit replacement. Run blockout, editor and stress --only blockout under hub coordination.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1509-b3-preserve-compatible-edits.md

## Outcome
Implemented blockout_reapply::Session in src/scene/blockout_reapply.cpp and ten tests in tests/test_blockout_reapply.cpp on 5e67f8624. Session holds the accepted mesh and origins in memory, rejects ambiguous face loops and requires artist face anchors on moved planes. Transfers points only where the offset is known. Dense meshes over the interactive limit (16,384 generated corners or vertices, 32,768 edited) require review. A pending replacement checks both mesh identities and revisions before approval.

Hub integration patch C:/blab/p127/returns/B3-wiring.patch targets BlockoutState, Editor::blockout_land, the B2 Inspector and console, and Learn after B2-wiring.patch. B2 convert already captures the baseline. Verified patch applicability with git apply --no-index --check against scratch copies including B2. py tools/dev/changelog.py check passed (471 fragments). Windows, Linux, editor and blockout stress runs, joined UI and undo checks and independent review remain pending Hub resource assignment.

Review repair (findings 3 and 4). blockout_pair::complete_surface gates conversion and reapply on skipped, refused and failed stack inputs. Session::approve remaps source slots on a private copy and rechecks renderer tables before replacement. tests/test_blockout_reapply.cpp adds missing operands, two paints through undo and scene reload, reordered slots, stale renderer and invalid slot cases. Hub scheduling still required for all native evidence.
