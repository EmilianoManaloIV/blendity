# 1451 Keep Unity reusable materials on mesh refresh

- **Status:** approved for dispatch
- **Authorization:** Hub investigation 1451 for #555 and #556
- **Requirements:** R-05, R-11, tasks 1073 and 1093
- **Decisions:** no new protocol or dependency
- **Implementation:** material1451 on ed55af817
- **PR:** Hub integration pending

## Goal
Preserve a reusable material when an ordinary or chart mesh arrives. The 1413 relay omits legacy material messages, so a null slot there differs from production, where the legacy candidate normally exists. Both receivers nevertheless discard the applied reusable instance in the mesh path.

## Scope and likely files
Unity LiveLinkApplier.cs and Tests/Editor/BulkTests.cs. Leave material edits, transport, shader translation, local ownership gates, other receivers and the checker unchanged.

## Acceptance criteria
1. Mesh-only refresh preserves a live reusable instance in the same slot, with and without a legacy candidate.
2. Preserve artist replacements and in-place edits. Explicit material updates and remapped slots must still resolve normally.
3. Confirm the wire distinction and check shared applicability on ed55af817 and 3c2e0a50f.

## Verification
Focused CPU checks, independent review and changelog fragment. Hub runs native Built-in and URP replay, ordinary and chart updates, Undo and local override checks. No engine launch or build here.
