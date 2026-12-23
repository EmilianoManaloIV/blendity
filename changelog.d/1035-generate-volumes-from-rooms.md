## 2026-12-22 (round 1035): Generate Volumes From Rooms

**Asked:** Preview live and baked rooms together and apply selected sensor regions in one Undo step.

**Added (task 1035)**
- Generate Volumes From Rooms fits authored air on a cancellable worker, recovers supported baked rooms and accepts an explicit interior seed for a selected mesh.
- Choose a purpose, preset and grouping. Review the predicted member count, unchecked rows, locked groups and sources that need another preview.
- Apply checked rows together. The analytic members keep their room provenance and existing scene owners. Each source remains available for editing.

**Checked:** Eight acceptance cases cover mixed rooms, stale previews, generation conflicts, cancellation and one editor Undo. Independent source review passed. Joined runtime checks remain pending.

<!-- README -->
after: - **Block out** rooms and buildings: Blockout pieces that add to or cut one mesh, rooms, styled doors and windows,
  preview checked live and baked rooms as volume groups and apply the sensor members in one Undo (round 1035),

<!-- docs/USABILITY.md -->
after: | There was no interior of a real size to try a Blockout on
| A designer had to fit sensors by hand to rooms in a live or baked Blockout. (round 1035) | Generate Volumes From Rooms previews checked room sensors with member counts and applies them together. |

<!-- docs/ARCHITECTURE.md -->
after: | Opening parts as objects
| Room volume generation | `editor/vg124/generate.cpp` | Captures coherent source snapshots, fits room air on a cancellable worker and stages checked owner-local analytic members and presets for one editor Undo. |
