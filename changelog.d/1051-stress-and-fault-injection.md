## 2026-12-22 (round 1051): Stress Volume Groups and interrupted updates

**Asked:** Exercise overlapping regions, unloads, actor destruction, rebakes and disconnects.

**Changed (task 1051)**
- Add a 10,000-region overlap workload and focused regressions for interrupted saves, incomplete snapshots, shared streaming requests and cancellation.
- Check reference traces and report elapsed seconds and peak resident memory when running the native stress executable.

**Checked:** The reference lobby and 1,024-box stress paths each produced one entry and one exit. Native and sanitizer results await joined verification.
