# 0971: Prepare the Blendity 1.2.3 release candidate

- **Status:** in review
- **Authorization:** The owner requested release preparation and a one-time merge of PRs #547 through #551 and any necessary preparation PR after repair and passing checks.
- **Requirements:** R-07, R-09, Q-03, Q-04
- **Decisions:** ADR 0123 and ADR 0169

## Scope

Stage the cumulative editor with Auto Colliders after the ramp distance repair. Set the application version to 1.2.3. Keep the independent Live Link version at 1.2.1. Preserve the existing installation. Exclude tags and publication.

## Acceptance

Recheck ramp fitting with and without fused arithmetic. Run the changelog checks and verify the stack and hosted jobs for the proposed merge. Check clean packages, manuals and bridge archives against the candidate. Record outstanding release checks separately using round 0970.

After integration, fold the changelog on a preparation branch from main and verify the resulting PR before merging. Keep release authorization separate.
