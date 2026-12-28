## 2026-12-25 (round 1256): Windows installer rehearsal

**Asked:** Rehearse a Windows upgrade and its recovery before the 1.2.6 release.

**Added (task 1256)**

- Check extracted full Windows payloads and rehearse completed and interrupted upgrades on private copies. Verify restoration of the prior tree and preservation of synthetic project files.
- Document the disposable VM checks for fresh installs, shortcuts, full and fallback startup, bundled links, offline reopening and recovery.

**Checked:** All 12 Windows rehearsal tests and seven existing payload comparison tests passed. The tests cover both rollback paths, damaged copies, missing receiver files and stale versions. Changelog validation passed. The VM checks require the frozen installer and disposable snapshot.

<!-- tools/README.md -->
after: | `bench_world.py`
| `artist126/installer/rehearse.py` | Checks extracted full Windows payloads and rehearses completed and interrupted upgrades on scratch copies. See the [VM runbook](artist126/installer/README.md) for Windows behavior checks. | `py -3 -B tools/artist126/installer/rehearse.py PRIOR CANDIDATE` |
