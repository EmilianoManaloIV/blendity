## 2026-12-25 (round 1217): Separate artist commits from pushing

**Asked:** Make a local commit without sending it, or publish it after confirming the branch and destination.

**Changed (task 1217, ADR 0169)**
- Lock and recheck the reviewed selection before a local commit. Stop before pushing if another client advances the branch. If pushing fails, keep the local commit and allow a retry that sends only that commit's branch.

**Checked:** Added a disposable repository fixture for stale selections, excluded files, rejected pushes, push-only retry and concurrent staging and commits. Joined verification pending.
