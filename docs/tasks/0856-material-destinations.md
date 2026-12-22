# 0856: Material destinations and close-up Brick normals

- **Status:** in review
- **Authorization:** Owner-approved Studio plan via Hub, R-04 UV Editor, Materials and Textures
- **Requirements:** R-04
- **Decisions:** ADR 0017, 0038, 0164, 0185, 0189
- **Implementation:** assigned editor and CPU texture worker, independent review and joined checks via Hub
- **PR:** [#548](https://github.com/EmilianoManaloIV/blendity/pull/548)

## Goal
Show which material slot a selection assignment will change before the click. Keep local work usable after an online failure. Investigate close-up Brick cost without changing the finished image.

## Scope
- In scope are UV seam marking and packing controls, local and downloaded materials, texture assignment, offline handling and exact live normal evaluation.
- Exclude changing packing algorithms, provider policy, asset formats and export quality. A reduced motion preview needs a measured repeatable gain and exact final pixels after settling, cancellation and export. Prefer an exact improvement.

## Likely files
- src/editor/material_window.cpp, texture_window.cpp, online_materials.cpp, uv_editor.cpp
- src/texture/procedural_texture.cpp and texture_layers.cpp
- tests/test_online_materials.cpp, test_modeling.cpp and test_render.cpp

## Acceptance criteria
1. Identify the first material slot before assigning through Materials or Textures. Preserve other slots and Undo. Building or rebuilding surface images must leave material links alone. On Slot 0 reassignment, only the previous base texture's exact `#emission` output follows the new stack. Redirect it to an emitting surface or clear it for a non-emitting texture. Leave independent maps intact, including other channels of the same asset. Beyond the chosen slot, only edits that change whether the stack writes emission should add or remove automatic emission links. Keep custom emission maps and strengths intact. Automatic links use strength 1 for a previously dark material and restore 0 on unlink. Preserve non-default strengths on assignment and either transition.
2. Exercise seam marking, unwrap and packing. Download is separate from assignment. An offline request fails without changing the scene or blocking local choices.
3. Compare neighboring height evaluations to full color samples, including wrapping and fallback cases. Require matching image and live display SHA-256 and 1,280,208 different pixels against the strengthened [0866 baseline](0866-studio-baseline.md#reference-for-0856).
4. Compare both orders and stock variation in a quiet window. Retain an optimization only for repeatable gains exceeding variation. No approximate output on motion, cancellation or export.

## Tests and checks to run
- Reassign Slot 0 between two emitting surfaces, a non-emitting surface and a plain texture. Verify the previous automatic link follows or clears, while a separate image, a different texture's emission and a custom channel on the assigned asset survive.
- In the 0856 assets case, exercise both a warm cache and a first load with no cached images. Let the worker finish and verify a custom map on another slot and an unlit material using the same base remain unchanged. Assign Slot 0, then explicitly switch the emitting layer off and on. Confirm automatic links follow both edits while the custom map survives. Include strength 0.25 without a map and strength 3 on an automatic map. Undo both toggles, redo both, and check the stack and materials by object ID after each change. Joined rerun pending.
- Hub runs the 0856 cases and affected modeling, render, assets and editor groups on Windows and Linux, editor stress and CI per ADR 0134. Use the fake online transport in routine checks.
- Run the [0866 benchmark](../../tools/bench/0866-studio.cpp) on controlled Windows builds with the same object bank and the approved pixel reference.

## Risks and edge cases
Mixed selections, empty slots, shared materials, small docks, missing network, edited Brick layers, masks and mappings, remappers, non-square previews and floating-point rounding.

## Documentation to update
- changelog.d/0856-material-destinations.md with README, usability and any verified performance note.

## Outcome
Static review of [texture assignment](../../src/editor/editor.cpp) found that assigning into a null first element reset the entire vector. Assigning over an inline material shared by two slots also edited both. Keep the vector and detach the first material when shared. Assignment updates emission only on the chosen slot. A separate [surface stack update](../../src/editor/surface_ui.cpp) still propagates changed layers. The [Materials toolbar](../../src/editor/material_window.cpp), [Textures toolbar](../../src/editor/texture_window.cpp) and [Project menus](../../src/editor/project_window.cpp) identify the zero-based destination before assignment. The [catalog guide](../guides/online-materials.md) explains drag and drop to another slot. The [UV Editor](../../src/editor/uv_editor.cpp) checks mesh and Edit Mode requirements for both direct and overflow controls.

Exercise the six cases matching `0856:` in [assets](../../tests/test_assets.cpp), [online materials](../../tests/test_online_materials.cpp) and [modeling](../../tests/test_modeling.cpp). The catalog test uses a deterministic offline reply and a generated PNG ZIP, with no provider request. Independent static review approved tree `a16ce070` after adding a matching-base emission regression. Runtime of these cases and joined review remain with the Hub.

### Close-up controls
The 0866 driver measures three frames per display mode after warmup. In [Bricks](../../src/texture/procedural_texture.cpp) only Brick writes height. Noise targets albedo and Edge Wear targets albedo and roughness. A live normal needs two neighboring heights when the center is already available, or four for central differences. The [Brick generator](../../src/texture/texture_layers.cpp) computes spatially varying color jitter after height. Discarding that color work at neighboring samples keeps full color at the center. The experimental path required one height writer at normal blend and full opacity without mapping or masks. It was removed after measurement. The [normal test](../../tests/test_assets.cpp) compares normals with and without the initial unit mask. Both modes must agree across tile boundaries.

The [existing drag preview](../../src/texture/procedural_texture.cpp) uses separate cached planes. The 0866 image mode is a comparison control for the cost of skipping live evaluation. Its different pixels rule out using it as a final result. No preview switch or export path change in this round.

### Measurement method

Use the Windows x64 full-library MSVC 14.51 engine bank from 0866, no LTCG, four requested threads. Scratch directory `C:/blab/0856-proof1` contains the following:

- `pair.py` launches stock, candidate, candidate, stock followed by four stock controls. Each fresh process runs only the shade route of [0866](../../tools/bench/0866-studio.cpp). [The strict parser](../../tools/bench_studio.py) checks each display SHA-256, work count, exact frame repeat, difference count and completion marker. Compare the median of each process's three frames. Require a lower live median in both orders and both deltas above the larger absolute adjacent paired stock drift. Check image-only controls separately.
- The stock binary is the [0866 reference](0866-studio-baseline.md#reference-for-0856). Candidate SHA-256 `d2f0c113d81d5cd7075952cfb940e25c282977d0a03a7fd1ebafc87cd2adba27` reuses its probe object, replacing only procedural_texture.obj and texture_layers.obj at zero-based indices 186 and 189 of 360. The candidate changes no class layout.
- `motion.cpp` (SHA-256 `c5be90fd7b8429262d110c724c71e36cd4f7929cbe60d0178e26f931d6271553`) uses the stock engine. Move the same camera from x=0 through 0.02, 0.04 and 0.06, looking at the origin. Measure image and live modes separately. At the last pose, substitute image maps and then restore live shading. Require exact independent references for each mode. Cancel a second move back to the start and require exact starting pixels. Compare all seven [separate PNG exports](../../src/texture/smart_material.cpp) by SHA-256 before motion, after release and after cancellation. The untimed smoke passed these checks. This exercises renderer inputs directly, without an editor gesture or any new quality mode.

### Result and decision

The first timed set completed all eight processes, with all 48 static frames matching their own reference. Every process reproduced both 0866 display hashes and 1,280,208 different pixels. These are medians in milliseconds per 1920 x 1080 frame, three frames per process. A is stock. B is the proposed height-only shortcut.

| Mode | A | B | B | A | Stock controls in order |
|---|---:|---:|---:|---:|---|
| Live | 471.391 | 480.360 | 470.629 | 322.244 | 314.326, 314.722, 326.376, 333.180 |
| Image | 206.716 | 206.615 | 229.422 | 194.351 | 144.496, 146.234, 150.775, 151.146 |

Both live pairs missed the gain criterion. Image-only controls shifted substantially even though they did not use the shortcut. The measurements establish no repeatable benefit and cannot attribute the slowdown. Removed the experimental code. Receipt `pair1/results.json` SHA-256 `ed9e4c061a8eef197daa37050f1cf9de0b11ce1e7e75b31ff4ae76a8b5228be0`.

In three fresh motion processes, the three-pose median fell from 322.774, 319.466 and 319.200 ms live to 146.411, 146.183 and 144.735 ms using image inputs. Each ran image first. The final moving image differed from live. Restoring live after motion matched the independent last pose and returning to the starting pose matched its reference. Seven PNGs matched before motion, after release and after cancellation in every process. Receipt `move1/results.json` SHA-256 `f479482cba2057e023fbb04bb6e3848355b13d3a393088328e6a14d1ccc3193e`. This driver used a stock engine and its own executable (marked B in that receipt). It did not exercise an editor gesture, redraw scheduling, or GPU export. No preview switch shipped. Both receipts include process and caller CPU, peak working set and raw sample rows.

Source references include [UV packing](../decisions/0185-uv-packing.md), [online provider boundary](../decisions/0189-online-materials.md), [live samples](../../src/texture/procedural_texture.cpp) and [Brick generator](../../src/texture/texture_layers.cpp).
