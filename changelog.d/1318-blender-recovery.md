## 2026-12-26 (round 1318): Recover replaced Blender meshes

**Asked:** Connect Blender native assets to paired project recovery.

**Changed (task 1318, ADR 0230)**
- Paired snapshots index generated mesh, material and texture data-blocks and their scene users. Superseded meshes can be kept in the mesh picker. Expiry requires current local confirmation.
- Two-way sync can send an explicit local removal request for separate confirmation in Blendity.

**Checked:** Synthetic Blender session and recovery checks. Native save, reopen and joined sender verification remain Hub work.

<!-- README -->
after: Unity saves linked meshes under
Paired Blender projects keep replaced mesh data available for recovery inside the blend file.

<!-- docs/USABILITY.md -->
after: | Live Link took four manual steps each session
| Replacing a Blender mesh could discard its data. (round 1318) | Keep a recovered mesh in the Blender mesh picker. |
