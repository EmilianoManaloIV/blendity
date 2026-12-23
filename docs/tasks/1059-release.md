# 1059: Release and local installation

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** draft #553 via Hub

## Goal

Join reviewed revisions, coordinate package versions with each bridge owner, publish a draft, perform clean builds and package all four bridges. Rehearse rollback and update the local installation on verification.

## Scope

Own Release and local installation within Quality and delivery. Start inputs from 1013. Additional acceptance inputs from 1053, 1054, 1055, 1056, 1057, 1058. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- VERSION
- packaging/
- src/editor/livelink_install.cpp
- tools/vg124/install/
- docs/tasks/1059-release.md
- tests/vg124/test_1059.cpp
- changelog.d/1059-release.md

## Acceptance criteria

1. Verify exact installed files, Start menu, full and fallback launch, packaged bridges in isolated projects, three-scene reconnect and existing preferences. Report CI, hashes and any missing evidence. Owner retains merge and release.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Quality and delivery acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Candidate checks

Mirror packaging/windows/blendity.iss in a read-only Python 3.11+ verifier. Compare full or lite payload files by relative path and SHA-256, excluding only root Inno uninstall records. Check all four descriptor versions against VERSION. Only --rollback accepts retained 1.2.3 inputs with their historical 1.2.1 bridge versions. Exercise synthetic full, lite, missing, extra, changed, stale descriptor and rollback fixtures. Test the Python command directly without adding a native group. Keep real installs, shortcut checks, preference and scene checks, hosted builds and publication with Hub. Independent test and review receipts go in the task return.
