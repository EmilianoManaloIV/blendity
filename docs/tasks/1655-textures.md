# 1655 Texture editing and assignment
- **Status:** in review
- **Authorization:** Mouse-first audit findings. No app commands for unverified steps.
## Reproduction
Installed Full > Shading > Textures > New > Architecture > Bricks. Scroll down to Rows then drag 8 to 16. Preview changes, Undo restores 8. Assign to Selection fails with a generic MeshRenderer warning when a Room Hemisphere piece is selected. Selecting the Blockout parent works for Slot 0. Preserve authored surface choices, avoid changing unrelated rooms.
## Ownership
Tests lane owns tests/test_assets.cpp only. Inspect failures at 753, 755, 816, 1248 and 1249 in C:/bdwork/audit1650/linux-all.log. Real pointer interaction must scroll offscreen fields into view. Preserve expectations for typed input, 256 drag, live update, undo and redo. Diagnose before editing. No app commands or builds.
Hub owns src/editor/editor.cpp and src/editor/texture_window.cpp to explain why a piece lacks a renderer and how to apply the texture. Add a targeted regression for the warning. Verify in desktop before command checks.

Windows Full and Lite focused acceptance passed (175 checks each across 1653-1657, local-build/verification/audit1650). Independent review cleared findings. Linux and desktop follow-up tracked in 1650.
