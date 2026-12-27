# 1450 Preserve Unity atlas page identity on first import

- **Status:** in review
- **Authorization:** Hub 1450 after two clean Built-in failures on b7c825b5a
- **Requirements:** preserve lightmap replay, pending binding and Undo ownership
- **Decisions:** no new dependencies
- **Implementation:** unity1450
- **PR:** Hub integration pending

## Goal
Resolve the first-import identity mismatch at BulkTests.cs line 463. A warm project passes and can conceal the failure.

## Scope and likely files
Hub revised scope after matching native IDs on first import. Shared test-only patch on 12a9cd4ef for both branches in BulkTests.cs and fragment. No staging, transport or project changes.

## Acceptance criteria
1. The first valid atlas page in a fresh project remains the same persistent texture on the link and renderer through an unmatched legacy bind and rejected delta.
2. A valid delta, clear and Undo restore the correct pixels and the original native page identities. Preserve placement, corner, ownership, local lighting and collision guards.
3. Keep link reference checks. Across the native boundary require live Unity identity, instance ID, persistent asset identity and exact pixels instead of managed wrapper identity, including after Undo. Verify the fresh path and reuse with Unity 2022.3.22f1 Built-in isolated EditMode. Recheck adjacent lighting cases in the granted window.

## Verification
Record native identities in a diagnostic scratch copy, test uninstrumented final code in disposable projects, review the diff independently and run fragment checks. No native work outside the Hub slot.
