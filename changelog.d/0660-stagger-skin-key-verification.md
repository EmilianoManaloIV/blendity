## 2026-12-03 (round 660): Spread periodic skin-cache checks across posing frames

**Asked:** Reduce brief stalls while dragging a physics-enabled rig.

**Changed (task 0660, ADR 0124)**
- Start skin dependency checks at different phases. Each cache still checks within 64 kept requests and repeats every 64.
- Keep immediate invalidation for ordinary mesh and bone edits and retain the explicit every-request verification mode.

**Checked:** Across 480 measured physics-enabled IK/FK movements, missed deadlines fell from 18 to 2. Both FK gestures met the 16.67 ms budget on every move. One IK interval exceeded the budget in each scene.

<!-- docs/ARCHITECTURE.md -->
append:
## Round 660: skin-key verification phases

Each runtime skin cache receives its initial check phase under the existing skin mutex. Periodic verification still runs every 64 kept requests. See [task 0660](tasks/0660-stagger-skin-key-verification.md).

<!-- docs/PERFORMANCE.md -->
append:
## Round 660: staggered skin-key verification during posing

SideRail FK's worst movement interval fell from 19.79 to 14.34 ms, with all 120 timed moves within budget. SideRail IK's worst fell from 23.67 to 16.82 ms, with one miss out of 120. See [task 0660](tasks/0660-stagger-skin-key-verification.md) for standalone Shinano measurements, first-move timings, and cache correctness checks.
