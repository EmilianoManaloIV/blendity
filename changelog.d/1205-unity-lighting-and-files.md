## 2026-12-26 (round 1205): Unity linked probe groups and baked lighting

**Asked:** Bring probe groups and compatible baked lighting into Unity without overwriting local edits.

**Changed (task 1205, ADR 0214)**
- Unity creates a native Light Probe Group in authored order. Edit it locally to keep your changes. Preview imported SH only against a matching Unity bake.
- The bridge checks the Light Volumes package and bake API before offering volume support. A missing or mismatched lightmap binding keeps the installed page.

**Checked:** Added Unity replay cases for transformed points, stale and malformed groups, local overrides and SH filtering. Pipeline, package refresh, scene reload and joined engine runs are pending.

<!-- README -->
after: Unreal Live Link accepts static Auto Collider sets
  Unity receives linked Light Probe Groups and offers imported SH preview for matching Unity probe layouts (round 1205).

<!-- docs/USABILITY.md -->
after: | Live Link took four manual steps each session
| Authored probe groups required manual placement in Unity. (round 1205) | Live Link places the native group. Bake in Unity to establish a matching layout before previewing imported SH. |
