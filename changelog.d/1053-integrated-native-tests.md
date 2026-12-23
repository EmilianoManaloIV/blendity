## 2026-12-22 (round 1053): Volume Group Play and reload checks

**Asked:** Check lobby transitions and shared triggers in both native builds.

**Changed (task 1053, ADRs 0196, 0202–0204)**
- Added Play, Stop, Undo and scene reload tests with a live exposure change and a compound visitor crossing a shared trigger.
- Added a runner for the reference data, native integrations and Auto Collider regressions.

**Checked:** Reference fixture hashes and lobby trace, C++17 syntax against producer headers. Joined native runs pending Hub verification.
