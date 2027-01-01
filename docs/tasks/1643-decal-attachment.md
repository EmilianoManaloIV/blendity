# 1643 Decal attachment
- **Status:** in review
- **Authorization:** Owner approved the decal test plan. Local verification only, no publication.
- **Decisions:** ADR 0251 and 0252
## Goal and scope
Geometry lane owns new src/scene/decal_attachment.h and .cpp plus tests/test_decal_attachment.cpp run_decal_attachment_tests(). Implement smart surface attachment with barycentric tracking and conservative reconstruction for individual targets. Hub integrates in decal_editor.cpp. Return adjusted projector matrix. Serialize anchor via std::string.
## Acceptance and testing
- **C1** Use a folded cloth, sculpted rock and posed shoulder. Apply an asymmetric image across seams, creases and poles. Check orientation, stretching and bleed onto nearby folds.
- **C2** Track marked surface points through poses and shape changes. Compare automatic attachment with a frozen wrapped decal. Record drift relative to the local surface.
- **C3** Test subdivision, sculpting and topology changes. Reconstruct attachment automatically when the match is clear. For ambiguous matches, propose retaining the last valid result and flagging the affected region for review.
- **C4** Scrub animation forward and backward, save, reopen and undo. Verify deterministic placement, stable target identity and no duplicate layers.
## Evidence
Hub runs joined Windows and Linux tests on scratch projects. Keep independent results in this task and changelog.d/1643-decal-attachment.md.

GCC syntax passed for src/scene/decal_attachment.cpp and tests/test_decal_attachment.cpp using the dependency-free flags from build.sh. The joined Windows Full compilation included both files in C:/bdwork/full-audit.log. The hub owns the combined test execution.

The implementation tracks each single planar or conforming placement with a triangle and three weights. A stable mesh uses its current positions. Reconstruction searches within eight percent of the old triangle's longest side and requires a normal dot product of at least 0.85. Close disconnected matches are left for review. See decal::attach and find_surface in src/scene/decal_attachment.cpp. The Editor stores the anchor in SurfaceDecal::reflect, and decal_refresh retains the last output after an unsuccessful reconstruction.
Windows Full passed all five attachment tests and the joined run logged 9,558 checks with zero failures in C:/bdwork/full-run.log. The initial sleeve test measured the local X axis of the 180-degree projector. The saved scene in C:/bdwork/full-51c31e7c/PROJECT/Assets/Scenes/ShoulderTracking.scene showed the expected movement in world space. The corrected test checks the world-space displacement of 0.35 m horizontally and 0.1 m vertically with the original 0.0001 m tolerance. Rebuilt via C:/bdwork/build.ps1 full attachcheck and ran C:/bdwork/test.ps1 full in scratch project C:/bdwork/full-8cccfde5. Hub owns the remaining platform and stress runs.
