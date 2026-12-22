## 2026-12-22 (round 991): Select completed Blockouts for collider previews

**Asked** Prepare several selected Blockout pieces or groups for simple collider generation.

**Changed (task 0991)**
- Open Auto Colliders and choose **Select Blockout Result** or **Select Blockout Results**. Each completed mesh includes all its pieces and cuts. Check the doorway clearance in the preview.
- The action follows active empty folders, keeps explicitly selected ordinary meshes and selects each result once. It leaves the pieces and existing colliders alone.

**Checks** Added Inspector click tests for grouped selections, pinned Inspectors, excluded children and the single and batch controls.

<!-- README -->
after:   [Preview automatic colliders](docs/tasks/0871-compound-colliders.md#using-auto-colliders)
  Select Blockout pieces or their folders and choose **Select Blockout Results** in Auto Colliders to preview complete meshes together.

<!-- docs/USABILITY.md -->
after: | A single box closes a doorway.
| Selecting Blockout pieces left the finished meshes hard to find for collider generation. | Auto Colliders can select each whole result once, including its cuts, while keeping deliberately selected meshes (task 0991). |
