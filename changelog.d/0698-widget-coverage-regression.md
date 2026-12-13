## 2026-12-04 (round 698): Fail the local chain on new widget coverage gaps

**Asked:** Restore the local release verification chain and catch new widgets that lack a test by label.

**Changed (task 0698, ADR 0166)**

- Record the 173 uncovered widget keys from PR #528. The chain still requires coverage for every required route and reports new and stale widget gaps by kind and label. The standalone strict check still fails on every uncovered widget.

**Checked:** On the PR #528 source, both the ordinary and baseline-aware checks passed with zero uncovered required routes out of 398. Strict mode reported all 173 uncovered widget keys out of 210 and exited 1. All three modes printed the same inventory.
