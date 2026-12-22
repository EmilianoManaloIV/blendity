## 2026-12-21 (round 957): Batch Auto Collider previews

**Asked:** Inspect failed fits and compare the cost of selected objects before applying a batch.

**Changed (task 0957, ADR 0196)**
- Keep failed results and their diagnostics visible separately. Show cost for all ready fits and the selected subset.
- Start with auto-refit off. Recheck every selected object before handing the set to the editor for one Undo step. A stale fit clears the selection so a retry cannot silently apply fewer objects.

**Checked:** Native batch and editor checks pending Hub integration.

<!-- README -->
after: Bend individual Blockout pieces along a path with the Curve modifier.
Preview Auto Colliders across objects, filter failed fits and compare the selected cost with the full ready set.
