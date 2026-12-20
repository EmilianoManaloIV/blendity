# 0864: Paired Studio regression measurements

- **Status:** approved for dispatch
- **Authorization:** owner-approved Studio 1.2.1 plan, assigned by Hub
- **Requirements:** Q-04, Q-06
- **Decisions:** ADR 0056, 0105, 0123
- **Implementation:** benchmark tooling, independent verification through Hub
- **PR:** pending Hub integration

## Goal
Identify slow operations and distinguish measured candidate changes from baseline variation.

## Scope
- Reuse the [0866 workload](0866-studio-baseline.md) on matching builds in an exclusive Hub window. Keep Windows and Linux evidence separate.
- No changes to editor behavior, budgets or saved baselines.

## Likely files
- tools/studio_pairs.py and tools/test_studio_pairs.py

## Acceptance criteria
1. Surround alternating baseline/candidate and candidate/baseline pairs with baseline/baseline controls. Require fresh per-pass projects, exact build identities, equivalent build options and a matching runner, platform and thread count.
2. Reparse all six raw route logs. Require equal work, adjustment and Undo evidence, UV coverage and both display hashes before comparing any timings.
3. Preserve raw runs and pair deltas. Rank operations by candidate median and report slow frames, caller and process CPU, cumulative peak memory, control spread and regressions. Withhold improvement claims until independently reviewed.

## Tests and checks to run
Exercise synthetic complete and corrupted runs offline. Hub conducts the reviewed native comparison alongside the affected groups on both platforms. Run the full registered stress checks in [0872](0872-final-stress.md).

## Risks and edge cases
The 0866 proof only compares exact pixels for Bricks. Other routes establish fixture results and work counts. Check feature-specific outputs separately. Peaks cover the whole process and CPU zeroes can reflect clock resolution. Samples within one stroke are correlated.

## Documentation to update
Include tool and performance entries in changelog.d/0864-studio-pairs.md.

## Outcome
Pending verification.

### Collection and audit

Compile both probes with the [0866 instructions](0866-studio-baseline.md#reproduce-and-verify) from the matching sources. The Hub records both build logs, library versions, machine and window before starting. Use the same settings on both sides. Keep the reports outside the checkout.

```text
py -3 -B tools/studio_pairs.py NEW_DIRECTORY collect --baseline BASE_PROBE BASE_COMMIT --candidate NEW_PROBE NEW_COMMIT --settings "machine, flags, libraries, quiet window and build log paths"
py -3 -B tools/studio_pairs.py NEW_DIRECTORY audit
```

The plan uses AA, AB, BA, AB, BA, AA with A the baseline. Each entry in a pair starts a fresh [0866 runner](../../tools/bench_studio.py) with one pass. Retain plan.json, every results.json, route log and the JSON on stdout. Source commits and equivalent build options are operator declarations. The runner records executable hashes. The [auditor](../../tools/studio_pairs.py) checks receipt identity and reconstructs measurements from logs. It cannot establish the provenance or chronology of copied files independently.

Pair deltas use candidate minus baseline within each pair of pass medians. Control spread is the largest absolute AA difference. The four paired passes per side supply pooled medians, nearest-rank p95, maximum and CPU and memory summaries. With fewer than 20 samples the p95 is the maximum. Inspect all slowdowns alongside control spread and existing budgets. A median growth above 20% is a triage flag. Rank by cost per operation and qualify frequency separately. Keep prior fixed-order figures descriptive.

Offline checks passed with `py -3 -B tools/test_studio_pairs.py` (five cases). No native comparison or timing claim yet.

### Review follow-up
Reject a receipt copied from another slot or produced with a conflicting command. Verify each pass has its own resolved project directory and native scratch marker. Keep runs at the original absolute paths during audit.

### First Windows comparison

The Hub used MSVC 14.51, Blender libraries and RTC, optimized without LTCG on a Ryzen 9 5900XT with four requested threads. The AA AB BA AB BA AA schedule compared db082145 and 85ab9adf. Twelve fresh passes completed with no competing build or test process logged. The independent audit reproduced both pixel hashes and 1,280,208 different pixels between display modes. Raw receipts are in C:/blab/hub-timed-0864/first with the lock log C:/blab/hub0864first.log.

| Operation | Baseline median ms | Candidate median ms | Candidate p95 ms | Largest absolute AA delta ms |
|---|---:|---:|---:|---:|
| bricks_live | 306.138 | 322.641 | 330.343 | 0.613 |
| bricks_image | 140.338 | 143.193 | 147.105 | 3.327 |
| obj_decode | 36.154 | 35.693 | 36.510 | 1.886 |
| extrude_frame | 30.144 | 31.118 | 32.512 | 3.659 |
| first_open | 25.727 | 27.270 | 28.103 | 2.291 |
| adjust_frame | 21.980 | 22.676 | 23.351 | 2.627 |
| warm_open | 21.185 | 22.255 | 22.617 | 2.102 |
| compact | 2.854 | 2.926 | 3.003 | 0.149 |
| standard | 2.910 | 2.887 | 3.031 | 0.267 |
| quick | 0.962 | 1.013 | 1.044 | 0.234 |
| draw_release | 0.736 | 0.702 | 0.808 | 0.115 |
| draw_move | 0.625 | 0.630 | 0.699 | 0.120 |

Live Bricks was slower in every comparison, by 11.672 to 17.048 ms versus a maximum control spread of 0.613 ms. The pooled median rose 5.39 percent. Median process CPU rose from 1195.31 to 1289.06 ms. Peak process memory rose from 70,037,504 to 70,115,328 bytes. The image-only comparison did not consistently exceed control variation. The other operations also lacked consistent separation. No direct cause was established. The texture and raster source paths did not change between these revisions. Repeat with matching object order before attributing this to a particular implementation.
