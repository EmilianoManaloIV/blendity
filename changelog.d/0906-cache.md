## 2026-12-20 (round 0906): Release stale textures after failed reloads

**Asked:** Reduce retained image memory while preserving active resources.

**Changed (task 0906)**
- When a changed or removed image fails to reload, the cache releases its stale copy.
  Materials still using the old image keep it.

**Checked:** Full Windows passed 229 checks over 20 image replacement cycles. Joined benchmarks remain open.
Windows and Linux runs and independent verification are pending.
