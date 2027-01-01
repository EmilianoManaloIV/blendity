# 1645 Decal architecture
- **Status:** in review
- **Authorization:** Owner approved the decal test plan. Local verification only, no publication.
- **Decisions:** ADR 0251 and 0252
## Goal and scope
Independent architectural fixtures in tests/test_decal_architecture.cpp void run_decal_architecture_tests(). Real Blockout and editable geometry. Validate exclusions, cuts, conversion and mixed UV policy. Hub owns implementation and runs.
## Acceptance and testing
- **B1** Build nested rooms with window and door cuts, columns, trim, stairs, a dome and thin partitions. Check foreground occlusion, corners, seams and intentional openings.
- **B2** Repeat on joined sections, converted meshes and mixed editable Blockouts. Check materials, lightmap UVs, transforms, handles and cut shapes before and after edits.
- **B3** Place one sign across several surfaces. Test first-hit, depth, backfaces, exclusions, mirrored scale and partially hidden targets. Compare the preview with actual coverage.
- **B4** Move, resize, split, delete and restore hosts. Verify no stale pieces, floating decals or changes to neighboring geometry after undo and reload.
## Evidence
Hub runs joined Windows and Linux tests on scratch projects. Keep independent results in this task and changelog.d/1645-decal-architecture.md.
The first measurements used world axes for a projector-local mesh and sampled a red/blue texel transition. The corrected fixture measures local Z and samples the interior of the red region. The independent curved fixture then exposed a genuine 1.84089 square metre rear projection instead of 1.8. Preserving grazing surfaces in the occluder list corrected it. Windows Full, Lite and Linux logs for decal_architecture cover these cases. See local-build/verification/audit1642.
