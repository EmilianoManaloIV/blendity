# 0920: Count private paint snapshots

- **Status:** in review
- **Authorization:** 1.2.2 tasks 0892 and 0910, follow-up from 0919
- **Requirements:** R-04, Q-03, Q-04, Q-06
- **Decisions:** ADR 0123 and ADR 0134
- **PR:** #549

## Scope and acceptance

Report the additional heap storage held by a surface job for its private paint images. Include nested and mask layers and release the count with the job. Avoid a read of worker-mutated state. Add a focused regression, including the no-paint case. Leave the owner’s image and history behavior alone.

Use independent review and validation on the combined revision. Preserve live feedback, stroke cancellation, release, Undo and device fallback. Record limitations separately from functional checks.

## Outcome

12 checks covered the empty case, repeated source images, nested layers, masks and the interval between completion and landing. The estimate uses the capacities of seven private vectors at dispatch. It excludes allocator overhead and later worker loads.

Independent source review found no outstanding issues. The combined changes passed clean Windows release builds with and without optional libraries, incremental Linux release tests and focused Linux ASan and UBSan checks. See [live paint results](../perf/0910-results.md#live-paint-after-0919) for controls, limitations and group counts.
