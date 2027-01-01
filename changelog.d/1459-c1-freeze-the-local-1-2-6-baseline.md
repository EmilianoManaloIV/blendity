## 2026-12-28 (round 1459): Freeze the local 1.2.6 comparison inputs

**Asked:** Preserve a reproducible starting point for local 1.2.7 checks.

**Added (task 1459)**
- Record the Git commit and tree, Windows executable hashes and 16 fixture hashes. Create fresh room and volume projects from Git blobs with separate scratch trash.

**Checked:** Eight Python tests cover hard-linked executable and junction rejection before executable reads or scratch creation, isolation, repeated runs, hard links and stale or missing inputs. The room and three volume scenes matched their generators. Native launches remain unverified.
