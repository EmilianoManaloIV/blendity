# 1644 Decal accessibility
- **Status:** in review
- **Authorization:** Owner approved the decal test plan. Local verification only, no publication.
- **Decisions:** ADR 0251 and 0252
## Goal and scope
UI lane owns src/editor/decal_ui.cpp, lessons.cpp, texture_window.cpp and tests/test_decal_access.cpp run_decal_access_tests(). Implement and expose policy via Inspector and CLI, explicit approval, clear diagnostics. Audit usability, improve controls and test real events. Hub owns header. Hub also assigned the shared Inspector texture field in src/editor/panels.cpp for keyboard access and focus return.
## Acceptance and testing
- **F1** Enter through the native image picker, asset library and an image plane. Place, retarget, cancel and repeat using visible controls. Record every step that requires a command.
- **F2** Test every decal control, including channel switches, target scope, preview, fallback, UV repair, Freeze and Bake. Check labels, keyboard focus, Escape, undo and disabled-state explanations.
- **F3** Repeat critical tasks at 320, 480 and 720 pixel panel widths and 100%, 125% and 150% scaling. Inspect clipped labels, scrolling, reachable actions and contrast on light and dark surfaces.
- **F4** Verify keyboard operation, focus return after dialogs and status information beyond color alone. Check which controls expose names, roles and values to Windows accessibility tools. Record unsupported paths separately.
- **G1** Inventory Hub, project setup, menus, docked and detached panels, viewport, Inspector, shortcuts, preferences and recovery dialogs. Track each route as passed, failed, blocked or untested.
- **G2** Starting from default preferences, create a project and build an interior with Blockouts. Convert a section, add modifiers, model details, unwrap, texture and place decals using only UI controls.
- **G3** Repeat with an organic mesh. Include sculpting, material edits, animation, lighting, collision and save-only Live Link. Compare the UI result with an independently scripted reproduction.
- **G4** Fix verified usability problems as they appear. Retest the affected path and adjacent controls in both keymap presets where relevant. Preserve access to advanced operations.
## Evidence
Hub runs joined Windows and Linux tests on scratch projects. Keep independent results in this task and changelog.d/1644-decal-accessibility.md.

## Audit record

| Route | Evidence and outcome |
|---|---|
| Image plane, Inspector and viewport | The headless editor accepted real mouse and keyboard events at 320, 480 and 720 pixels with 100%, 125% and 150% scaling respectively. Unity and Blender keymaps, Dark, Light and High Contrast themes. Image selection, placement, cancellation, retargeting, UV generation, Bake, Wrap, Freeze and Auto Conform passed. |
| Textures library | The New menu and Decal from Assets submenu accepted a project image. The artist clicked a receiving surface. The resulting decal referenced the expected target and source. |
| Shared image field | F6, Tab, Enter, Escape and Space reached the image list, returned focus and changed the image. Before the repair, the Inspector texture field responded only to a pointer press. |
| UV policies | Commands exercised all three policies and explicit approval. Saved preview approval and the surface anchor survived a scene round trip. The additional UI test covers policy choices, channel switches and advanced controls in Essentials. |
| Contrast | All five themes met 4.5:1 for placement hints and fallback status against the panel background. A dark border surrounds the projection guide. |
| Windows accessibility | The toolkit tracks focusable controls internally. A source search for UIAutomation, IAccessible and WM_GETOBJECT in src/platform found no provider. Desktop name, role and value exposure requires a separate native audit. |
| Native image picker | The headless editor reports that native file dialogs are unavailable. The desktop chooser, focus return and interactive cancellation still need a desktop run. |
| Hub, project creation, preferences and recovery | The Hub's F6 navigation and compact layout are defined in src/editor/hub_shell.cpp. Project setup, recovery and preference dialogs still need separate interaction runs. |
| Menus, tabs and tools | Inspector, Textures and Scene were exercised. The other Window menu entries, including modeling, UV, sculpt, lighting, animation and Live Link, need full workflow coverage. |
| Artist workflows | The tests use directly built wall fixtures and a preset camera. Creating a project, modeling a complete interior or character and delivering it solely by UI remain open. |

The joined Full and Lite runners passed all six 1644 cases in C:/bdwork/full-run.log and C:/bdwork/lite-run.log. The follow-up test exposed a timing dependency on the 100 ms Inspector update delay. On Linux, matching checkbox hit areas to field rows by pixel coordinates also failed. The revised test advances the editor clock and finds checkboxes by label. The shared Inspector records the actual names for those event tests. The Linux decal_access group passed all 138 checks on the rerun recorded in C:/bdwork/linux-decal_access.log. The hub owns the combined suite and its logs. GCC syntax checks passed for the UI, shared texture field and first test set. Relevant sources include src/editor/decal_ui.cpp, src/editor/panels.cpp, src/editor/texture_window.cpp and tests/test_decal_access.cpp.
