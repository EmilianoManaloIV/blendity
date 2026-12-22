# 0908: combined workflows

- **Status:** in review
- **Authorization:** owner-approved [1.2.2 plan](https://chatgpt.com/space/page_27e06990b5b48191aa5a8fca51abd6e2) and explicit instruction to implement all 32 tasks
- **Requirements:** Q-05, Q-03, Q-04, Q-06
- **Decisions:** ADR 0123 and ADR 0134
- **Implementation:** Integration owner with independent verification
- **PR:** pending Hub integration

## Goal
Replay open → dense edit → paint → preview → Undo → save → reopen → export on the joined revision. Also run layered animation with two views and cancel a bake while changing projects.

## Scope
Use the [integration index](../perf/0880-index.md) for single-writer ownership. Integration inputs are 0883–0907. Preserve existing file formats and user settings. Exclude paused reviews and unrelated feature changes.

## Likely files
- `tools/verify_joined_122.py`

## Acceptance criteria
1. Compare results to isolated winners. Revert or revise candidates whose gains disappear or cause stale views, lost work, crashes or memory growth. Keep per-change receipts.
2. Retain reproducible evidence and report skipped paths separately. Verify equivalent results before claiming any speedup.

## Tests and checks to run
Verify the integration deliverable against the inputs above. Exercise the success and failure paths, check links and run the applicable tool tests. Record commands and receipts.

## Risks and edge cases
Stale outputs, mixed revisions, missing work and unmatched hardware can produce misleading results. Treat incomplete evidence as an open check.

## Documentation to update
- `changelog.d/0908-joined.md` and this task outcome.

## Outcome
Run py -3 -B tools/verify_joined_122.py <test-binary> <fresh-output>. Check checks.json against the reviewed build log. The editor case reuses a source scene, checks the cached CPU texture and Undo, compares topology and UV values, reimports the edited GLB point in world space, cancels a running bake and loads the second project entry in a fresh editor. Animation scrubs both CPU views against an isolated pose. The runner records binary and log hashes. It does not establish isolated speedups or device parity. BLENDITY_SOAK_SECONDS drives multiple cycles inside one process with fresh editors. Live window transitions and long-lived editor retention remain separate checks.

Hub follow-up. Independent review passed. Full Windows passed 34 editor and 29 two-view assertions. Seven editor cycles passed 226 checks. Joined stress and paired measurements remain open.

For the soak, take the export log cursor without copying earlier cycles. Print a separate retained message count periodically. Keep the existing application log policy and cycle markers. Compare memory growth with these counts before attributing any growth to a subsystem.
A 200-cycle Windows follow-up passed 6,402 checks. The console held 37 messages after cycle one, 3,106 after cycle 100 and 6,206 after cycle 200. Startup and file commands produce these messages. The application retains them until Clear. Avoiding the extra export copy reduces duplicate work but does not bound the log or explain all observed working-set growth.
