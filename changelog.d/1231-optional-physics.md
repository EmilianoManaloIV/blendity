## 2026-12-25 (round 1231): Optional physics for Blockout doors

**Asked:** Make collision an explicit choice and let artists inspect pending and applied shapes separately.

**Changed (task 1231, ADR 0204)**
- New Blockout door leaves start without physics. Select Physics Door to add a Box Collider and kinematic Rigidbody. Resizing an existing leaf preserves its physics settings and component removals.
- Show Applied Colliders and Show Preview control their own Scene wires. Collision Enabled controls simulation.

**Checked:** Windows Clang C++17 syntax checks passed on both product and both Blockout test files with the Hub header overlay. Joined runtime checks remain pending.

<!-- README -->
after: Compare [Auto Collider profiles]
Blockout door leaves can opt in to Physics Door, and collider previews and applied wires have separate visibility controls (round 1231).

<!-- docs/USABILITY.md -->
after: | Opening a door rebuilt the wall at every angle
| Door leaves received physics automatically, and a preview could hide applied wires. (round 1231) | Add Physics Door when a leaf needs collision. Show Applied Colliders and Show Preview can be toggled separately. |
