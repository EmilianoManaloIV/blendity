# 1672 Independent visibility of wrapped and baked decals
- **Status:** in review
- **Authorization:** Desktop decal stress and UI coverage requested by owner. Keep local.
## Reproduction and scope
Mouse1671 on UVFloor1660. Clicking Visible in Inspector for the UV decal restored the original floor and left the dome marked. Undo restored both. Hiding the wrapped dome removed 38 triangles and left the floor intact. Undo restored both.
## Acceptance and ownership
| Role | Files |
| --- | --- |
| Implementer | tests/test_decal_access.cpp and changelog.d/1672-visibility.md |
| Hub | This spec, builds and deployment |
Add a dedicated 1672 regression using existing DecalAccess and real mouse clicks at a compact width, test UV Texture and Wrapped Mesh visibility, preservation of host material or geometry and restoration after re-show or undo. Exercise simultaneous marks if feasible. Verify actual evaluated state. No new app commands or product edits. Re-read handles after undo. If a check fails preserve it for investigation. Hub handles Windows and Linux builds. No shared files with 1671.

Independent test inspection and review approved 1E07814A. Windows Full and Lite passed 92 checks each. Linux passed with 1,297 checks including harness checks. See local-build/verification/audit1650/*1672-access.log and linux1672.log. Two planar hosts in the automated test supplement the curved desktop fixture.
