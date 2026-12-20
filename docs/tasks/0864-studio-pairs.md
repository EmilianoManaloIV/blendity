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
