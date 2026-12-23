# 1048: Blender group metadata

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Expose readable group names, purpose, profile keys and membership in properties. Persist versioned metadata through save and reopen. Distinguish metadata from gameplay.

## Scope

Own Blender group metadata within Transfer and engines. Start inputs from 1011, 1012. Additional acceptance inputs from 1009. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- bridges/blender/
- bridges/blender/vg124_test.py
- docs/tasks/1048-blender-group-metadata.md
- changelog.d/1048-blender-group-metadata.md

## Acceptance criteria

1. Check duplicate names, subset selections and orphan cleanup. Preserve unrelated custom properties. No executable handlers or simulated engine behavior.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Transfer and engines acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Implementation and verification

Use the existing Stream and Applier with vg1 opt-in, owner-local JSON in blendity_vg1 and a read-only Object Properties panel. Validate a complete contiguous group before writing. Keep saved snapshots offline and clear stale groups on authoritative sync, removal or loss of references. Exercise duplicate labels, chunk replacement, stale sequence numbers, disabled groups, trigger subsets, orphan cleanup, legacy properties and save/reopen in bridges/blender/vg124_test.py. Coordinate Blender execution and independent review with Hub.

## Outcome

Blender 5.2.2 LTS factory background replay passed for vg124_test.py and ac123_test.py, including .blend save/reopen and local deletion followed by owner recreation. Nine independent Python cases passed including the lobby fixture. A repeated initial chunk now cancels assembly. The receiver caps duplicated shared settings at 16 MiB per group before writing. Independent review identified the local deletion and memory issues, both covered by regressions. Hub owns joined live verification, packaged checks, publication and CI.

## Joined receiver review

Cancel incomplete group snapshots if a referenced owner is removed and recreated between chunks. Collider changes invalidate pending trigger references while preserving pending analytic sensors. Test both cases and the next complete revision in the Python and factory Blender replays.
