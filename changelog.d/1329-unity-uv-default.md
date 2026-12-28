## 2026-12-25 (round 1329): Unity matches meshes without texture coordinates

**Asked:** Fix rejected Live Link assets when a lightmap adds a default UV channel.

**Fixed (task 1329, ADR 0183, 0213)**
- Unity now gives missing texture coordinates the same zero values as the lightmapped mesh. Authored coordinates still use the usual V conversion.

**Checked:** Offline GLB replay on r5 and r8 reduced UV mismatches from 456 to zero per run. Hub owns live replay.

<!-- README -->
after: Unity Live Link applies completed Blendity lightmaps
  Unity matches Live Link assets to lightmapped meshes even when the source has no texture coordinates.

<!-- docs/USABILITY.md -->
after: | Getting a scene into Blender or Unity meant exporting
| Unity could reject assets on a lightmapped mesh without texture coordinates. | Both deliveries now use the same default UV coordinates (task 1329). |
