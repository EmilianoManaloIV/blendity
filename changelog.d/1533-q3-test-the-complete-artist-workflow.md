## 2026-12-28 (round 1533): Reopen a recovered room after a collider-only commit

**Asked:** Check that an artist can recover a scene offline and commit one component while keeping other edits.

**Added (task 1533)**
- Exercise the Hub recovery controls and reopen both Git HEAD and the saved room in headless editors. Check that the light change stays local and the original scenes survive.
- Check a changed import source and a missing preferred editor. Require all three cases in the isolated workflow runner.

**Checked:** Both independent runner tests, the joined artist launcher check and nine review checks passed with the repaired runner. A failure row or second summary invalidates the report. Joined editor and Git tests await Hub verification.
