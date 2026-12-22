## 2026-12-21 (round 956): Inspect pending Auto Colliders

**Asked:** Check presets and part overrides before applying collision changes.

**Changed (task 0956)**
- In Auto Colliders, open Advanced Preview to choose a preset, size the avatar and inspect pending parts. Adjust geometry, material, layer or trigger and lock a part before applying.
- Preview selected objects together and choose which successful results to apply.
- Expand the pending preview to edit boxes, protect empty space or exclude a closed shell by face. Check clearance along a supported segment using world coordinates. This tests the preview geometry only.
- Choose Moving Objects for a Rigidbody in single or batch previews. If a saved advanced compound fails the geometry check, Jolt skips that object. Refit or remove the compound.
- Set separate missed and excess distance limits in metres. Load saved fit settings or reset the selected preset. Protected openings and required routes remain in force.
- After Split Box, the Inspector selects the half on the positive local axis so the next edit affects that half, even on a rotated box.
- Named collider exports use the base mesh or LOD0 once. Refit stale collision geometry before exporting.

**Checked:** See task 0956 for keyboard and integration verification status.

<!-- README -->
after:   [Preview automatic colliders](docs/tasks/0871-compound-colliders.md#using-auto-colliders) on a static mesh before using them in Jolt Play.
  Choose Advanced Preview to inspect pending collision parts and set per-part materials, layers and triggers (round 956).
