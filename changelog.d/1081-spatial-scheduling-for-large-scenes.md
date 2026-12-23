## 2026-12-22 (round 1081): Spatial scheduling for large scenes

**Asked:** Keep shared resources available when a Live Link peer moves between cells.

**Added (task 1081, ADR 0218)**
- The sender planner selects objects, visible sets, rooms, collections or cells. It prefetches neighbors and retains resident cells one ring farther out.
- Each peer stages one dependency-ordered update. A canceled transfer leaves the last acknowledged view intact.

**Checked:** CPU model of cell transitions and shared references. Native group ll125_1081, editor stress and live transfers await joined verification.

<!-- docs/ARCHITECTURE.md -->
after: | `avatar_message`, `springs_message`
| `ll125::streaming::Scheduler` (`editor/ll125/ll125_streaming.*`) | Per-peer scoped residency and acknowledged resource changes | Evaluated dependency catalog and cell adjacency | task 1081 |
