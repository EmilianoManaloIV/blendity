## 2026-12-22 (round 1011): Transfer Volume Groups over Live Link

**Asked** Share groups across owners without changing older clients or collision.

**Changed (task 1011, ADR 0209)**
- Add optional vg1 snapshots for trigger subsets, local regions and typed profile requests. Stage large groups until complete and retire each group independently.

**Checks** Exercise negotiation, typed round trips, repeated and interrupted updates, stale sequences and byte limits.
