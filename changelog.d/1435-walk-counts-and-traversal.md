## 2026-12-27 (round 1435): Stair counts and traversal checks

**Asked:** Reject inconsistent stair part counts and implausibly short
controller walks in the physics acceptance report.

**Fixed (task 1435)**
- Compare each receiver's unchanged stair fit across directions and stages,
  including Blender metadata.
- Require enough ticks for the horizontal distance across the flights.
  Document boundary crossings and the speed cap for native trace review.

**Checked:** 31 isolated Python tests. This validator change uses synthetic
fixtures. Native trace checks remain with the Hub.
