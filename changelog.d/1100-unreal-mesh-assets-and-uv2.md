## 2026-12-22 (round 1100): Keep Unreal mesh copies for static lighting

**Asked:** Save linked meshes for use after disconnecting.

**Changed (task 1100, ADR 0055)**
- Stage a Content folder, stable key, revision and saved material paths with Blendity.Mesh.Copy. Use Copy selected mesh in Live Link to create a static actor. Save the level to retain the placement. Matching copies reuse the saved revision.
- Preserve supplied lightmap coordinates or request native generation for previews missing UV2. Keep LODs, collision shapes and per-actor responses. Request Nanite with compatible materials and simple collision.

**Checked:** Nine CPU source checks passed. Joined Unreal editor, offline reopen, cook and packaged collision checks remain pending.

<!-- README -->
append:
- Unreal Live Link can copy a selected mesh preview into a saved static asset. See tools/ll125/tests/1100/README.md for the command, material requirements and offline checks.
