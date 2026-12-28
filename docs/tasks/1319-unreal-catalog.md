# 1319: Unreal paired asset catalog and recovery

- **Status:** in review
- **Authorization:** Hub wiring.json catalogunreal and approved 033–040
- **Requirements:** R-06, R-11, Q-03 through Q-06
- **Decisions:** ADR 0212, catalog126 v1
- **Implementation:** catalogunreal
- **PR:** Hub integration pending

## Goal
Keep native preview ownership, recovery and reverse removal scoped to a paired Unreal project.

## Scope
Bridge private LinkCatalog files, FBlendityProjectSync and isolated bridge tests. Preserve legacy and explicit 1313 bake ownership. Record native users by stable owner and material identity. Use type folders for generated data. Only private generated mesh copies qualify for recovery. Saved packages, shared and externally referenced assets remain protected.

## Acceptance criteria
- Require a committed matching complete inventory and current editor level. Never retire from absence. Persist source barriers, Restore and Unlink. Gate reverse on a specific confirmed local removal, two_way, current revision and separate source approval.
- Move only private generated data with explicit source retirement to Recovery. Restore on committed newer Undo. Default to seven days, require local expiry opt-in and revalidate scope, revision and integrity. Preserve old state on failed writes.
- Keep unrelated actors, saved scenes, local edits, shared maps, legacy peers and unsupported inventories safe.

## Tests and checks to run
Standalone C++17 disposable reopen and interruption tests plus existing ProjectSync126. Exercise missing authority, stale membership, duplicate IDs, changed retention, recovery and restoration. Hub owns native compile, editor, rendered and reconnect drills.

## Risks and edge cases
Late root replay, partial snapshots, edited data, session rollover, missing local permissions and write failures. No implicit deletion of Content packages.

## Documentation to update
changelog.d/1319-unreal-catalog.md and Hub samples and return.
