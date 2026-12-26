## 2026-12-26 (round 1407): Keep mirrored UV seams on reusable Live Link meshes

**Asked:** Prevent Unity from rejecting an unchanged static mesh when a mirrored UV island changes the tangent direction.

**Fixed (task 1407, ADR 0183 and 0213)**
- Reusable geometry now uses the same MikkTSpace tangent frames as ordinary and lightmapped mesh delivery. Vertices on opposite sides of a mirrored seam keep their separate tangent signs. The existing payload limit still applies.

**Checked:** 15 Python geometry, atlas and mesh controls passed. A CPU model reproduced the index mismatch and matched both routes with the fix. The native sender regression, joined builds, stress and live Unity checks remain with the Hub.

<!-- README -->
after: Unity saves linked meshes under
  Live Link keeps mirrored UV seams consistent when reusing a static mesh (round 1407).

<!-- docs/USABILITY.md -->
after: | Live Link took four manual steps
| Unity could refuse a reusable mesh with mirrored UVs after receiving its ordinary mesh. (round 1407) | Both deliveries split vertices at the same tangent seams. |
