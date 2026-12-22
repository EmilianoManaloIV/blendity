## 2026-12-20 (round 882): Distinguish missing stress measurements from completed work

**Asked:** Reconcile the 0872 registry and identify missing measurements before comparing performance.

**Changed (task 0882)**
- Report cold starts, UI uploads, GPU splats, reduced-library gaps, window placement and denoiser fallback in the audit. Validate Smart UV Project timings in milliseconds.
- Accept a separate reviewed receipt directory as a baseline and flag historical Markdown comparisons for review.
- Flag a paired section as incomplete when any valid baseline timing lacks a finite, nonnegative candidate value.

**Checked:** All 30 studio tooling tests passed. Archived replays validated 67 receipts per platform with 606 unmatched Windows rows and 520 unmatched Linux rows. Fresh platform baselines remain pending.
