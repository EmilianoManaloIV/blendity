## 2026-12-23 (round 1032): Pick and combine room volumes

**Asked:** Select separate rooms on baked meshes and organize them into labeled volume groups.

**Added**
- The Pick page previews baked rooms and shows room box footprints. Click a room, drag a selection box, or use the list. Add or subtract rooms, scroll through stacked rooms, and isolate a floor by height.
- Combine selected rooms across owners, split a subset of the active group, or reassign rooms to another group. Each edit creates one Undo step and preserves the scene geometry and hierarchy.

**Checked:** Six focused model and footprint tests passed 45 checks on Windows. Joined editor event and Undo checks are pending integration.

<!-- README -->
after: [Adjust stair returns, columns, frames and room shells]
pick individual baked rooms by floor and combine them into named volume groups across meshes (round 1032).

<!-- docs/ARCHITECTURE.md -->
after: | `allocate_scene_budget`
| `draw_pick`, `apply_pick_edit` (`editor/vg124/pick.*`) | Select existing region boxes or detached baked room previews and edit group membership as one Undo transaction. | Volume Groups | task 1032 |
