## 2026-12-22 (round 1015): Group occupancy events

**Asked:** Emit one group visit across overlapping members and multiple colliders on the same actor.

**Added (task 1015)**

- Reduce each fixed-step contact snapshot into ordered Enter, Stay and Exit records per group, logical actor and target.
- Emit cancellation records on removal and unload, and emit Stay for occupied groups during restoration so Enter actions are reserved for new visits.

**Checked:** Focused Windows tests passed all 376 checks and all seven reference event traces. Joined runtime verification remains pending.

<!-- README -->
after:   Choose Advanced Preview to inspect pending collision parts
  Volume Groups keep one visit per actor across overlapping members and emit a single exit on departure (round 1015).

<!-- docs/ARCHITECTURE.md -->
after: | `allocate_scene_budget`
| `vg124::OccupancyReducer` (`scene/vg124/events.*`) | Reduce complete fixed-step contact snapshots and teardown into ordered Volume Group events | Scene runtime and local action bindings | task 1015 |
