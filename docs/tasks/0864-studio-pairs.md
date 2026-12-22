# 0864: Paired Studio regression measurements

- **Status:** in review
- **Authorization:** owner-approved Studio 1.2.1 plan, assigned by Hub
- **Requirements:** Q-04, Q-06
- **Decisions:** ADR 0056, 0105, 0123
- **Implementation:** benchmark tooling, independent verification through Hub
- **PR:** [#548](https://github.com/EmilianoManaloIV/blendity/pull/548)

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

## Reviewed comparison at 44891412

On the same 5900XT, the baseline was db082145. Windows used MSVC 14.51 with Blender libraries and RTC, without LTCG. Ubuntu under WSL used GCC with release optimization and no optional libraries. Each platform ran twelve fresh passes at four threads in the same reserved window. Both used AA, AB, BA, AB, BA, AA. The second Windows layout experiment kept the earlier candidate 85ab9adf and put the hot objects first in both links.

All three runs matched the required work, adjustment, Undo and UV evidence. Within each platform the two display hashes were stable across passes and revisions. The counts of pixels differing between Image and Live were 1,280,208 on Windows and 1,280,203 on Ubuntu. This comparison does not establish cross-platform pixel identity.

The largest Windows baseline-only spread for Live Bricks was 39.91 ms. Its four paired deltas were -65.25, +0.98, +12.97 and +13.65 ms. The reordered experiment had medians of 524.06 and 516.90 ms with a control spread of 28.51 ms. The earlier 5.39 percent slowdown did not consistently reproduce. The two runs have different absolute costs, so the data cannot isolate code layout as the cause. No operation was slower in all four pairs beyond control variation. Retain the earlier finding and avoid a speed claim.

The following rows rank candidate wall medians. A and B are baseline and candidate. Times are milliseconds. CPU columns show candidate median caller and whole-process CPU time. Peak is the largest cumulative process peak in bytes, including work before the row. With twelve candidate samples p95 is the largest sample.

### Windows

| Operation | Median A | Median B | p95 B | Max AA | Caller CPU | Process CPU | Peak B |
|---|---:|---:|---:|---:|---:|---:|---:|
| bricks_live | 511.339 | 523.642 | 528.254 | 39.914 | 507.813 | 2046.875 | 70021120 |
| bricks_image | 216.073 | 223.507 | 227.550 | 12.331 | 218.750 | 875.000 | 61689856 |
| extrude_frame | 39.092 | 37.199 | 37.859 | 2.074 | 31.250 | 140.625 | 184954880 |
| obj_decode | 35.801 | 35.952 | 36.510 | 1.173 | 0.000 | 0.000 | 16744448 |
| first_open | 32.679 | 32.705 | 32.849 | 0.949 | 31.250 | 101.563 | 80281600 |
| adjust_frame | 29.558 | 28.536 | 30.007 | 4.345 | 31.250 | 132.813 | 191422464 |
| warm_open | 27.205 | 27.201 | 27.463 | 0.468 | 31.250 | 78.125 | 105271296 |
| standard | 3.507 | 3.023 | 3.134 | 0.842 | 7.813 | 7.813 | 18468864 |
| compact | 2.938 | 2.901 | 3.127 | 0.123 | 0.000 | 0.000 | 18604032 |
| quick | 1.049 | 0.989 | 1.151 | 0.253 | 0.000 | 0.000 | 18518016 |
| draw_release | 0.993 | 0.984 | 1.011 | 0.072 | 0.000 | 0.000 | 61587456 |
| draw_move | 0.905 | 0.873 | 0.965 | 0.023 | 0.000 | 0.000 | 61485056 |


### Ubuntu under WSL

| Operation | Median A | Median B | p95 B | Max AA | Caller CPU | Process CPU | Peak B |
|---|---:|---:|---:|---:|---:|---:|---:|
| bricks_live | 278.917 | 276.434 | 305.771 | 0.618 | 275.535 | 1099.445 | 61562880 |
| bricks_image | 123.190 | 123.906 | 132.545 | 1.420 | 123.758 | 493.537 | 53108736 |
| extrude_frame | 60.218 | 60.280 | 62.629 | 10.000 | 58.858 | 188.252 | 174882816 |
| adjust_frame | 43.887 | 43.246 | 44.314 | 1.496 | 41.637 | 163.103 | 208961536 |
| first_open | 39.344 | 38.731 | 43.693 | 7.347 | 37.513 | 72.786 | 71565312 |
| warm_open | 30.650 | 28.612 | 34.035 | 3.906 | 27.689 | 57.383 | 93200384 |
| standard | 3.223 | 3.196 | 3.455 | 0.202 | 3.201 | 3.203 | 50630656 |
| compact | 2.584 | 2.612 | 2.832 | 0.150 | 2.613 | 2.615 | 50630656 |
| obj_decode | 2.124 | 2.166 | 2.539 | 0.403 | 2.170 | 2.174 | 50630656 |
| quick | 1.028 | 1.029 | 1.076 | 0.122 | 1.030 | 1.032 | 50630656 |
| draw_move | 0.784 | 0.786 | 0.971 | 0.005 | 0.758 | 0.972 | 56725504 |
| draw_release | 0.835 | 0.778 | 0.966 | 0.058 | 0.779 | 0.942 | 57044992 |

Independent review recomputed the control thresholds and comparisons for all 36 rows. None showed consistent improvement or regression outside control variation. On Ubuntu the Live Bricks slowest sample rose from 282.00 to 305.77 ms, despite the slightly lower median. The largest process peaks over all routes rose from 191,197,184 to 191,422,464 bytes on Windows and from 208,433,152 to 208,961,536 on Ubuntu. These routes do not cover sustained idle CPU or repeated large-list opening.
