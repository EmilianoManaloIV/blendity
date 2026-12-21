# 0925: Report memory drift from completed endurance runs

- **Status:** in review
- **Authorization:** 1.2.2 tasks 0908, 0909 and 0910
- **Requirements:** Q-03, Q-04, Q-06
- **Decisions:** ADR 0123 and ADR 0134
- **PR:** #549

## Scope and acceptance

Produce an offline report from the two-hour soak receipt without altering the workload, existing evidence or release gates. Check the plan, completion, file hashes, native counts, sample order, valid byte counts, peak consistency and time coverage. Show first and last ten-minute medians, the intervening ten-minute windows, peak, largest sample gap and available retained log entry counts. Allow earlier receipts with no log counts, making the gap explicit. Flag sparse sampling. Refuse partial or inconsistent evidence. Keep residency separate from retained allocations and avoid attributing changes to a particular subsystem.

Verify with independent synthetic tests, a real existing receipt and review. Run the current 9c68b199 clean build separately for two hours. Publish its result only after it finishes.

## Outcome

Run `py -3 -B tools/endurance_122.py <completed-soak-directory>`. It reads plan.json, summary.json, soak/run.log and soak/memory.csv and prints JSON. Exit 1 refuses invalid or pending evidence. Exit 2 produces a report with warnings for gaps over five seconds or missing log counts. Exit 0 means the report has neither warning. None of the exit codes certifies a release or rules out leaks.

Independent review added checks for the run selection and invocation, timeouts, log count progression and platform differences in peak measurement. Windows may report a higher final peak from the process handle after exit. On Linux, the collector derives the peak directly from the sampled high-water marks. The hashes bind the log and measurements to their receipt. Matching that receipt to a reviewed build remains a separate check.

Run `py -3 -B tools/test_endurance_122.py` and `py -3 -B tools/test_soak_122.py`. The [verification record](../perf/0910-results.md#endurance-and-recovery) includes the independently calculated historical comparison. The earlier evidence remains unchanged.
