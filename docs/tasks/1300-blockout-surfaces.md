# 1300: Preserve Blockout surface assets through Bake and Unbake

- **Status:** in review
- **Authorization:** approved 1.2.6 plan, Hub wiring 1300 fixmaterial
- **Decisions:** none needed

## Goal and scope
Resolve eleven per-face binding failures in win4 a126_material. Trace the editor path from live slots to baked and rebuilt slots. Limit changes to the material binding or fixture fault and regression checks. Preserve existing names, default slots and unrelated wiring.

## Likely files
- src/editor/blockout_editor.cpp or the material asset loader as indicated by reproduction
- tests/artist126/material/a126_material_surfaces.cpp
- changelog.d/1300-blockout-surfaces.md

## Acceptance criteria
1. Live room, parent, piece and face paint resolve to the assigned assets, including default faces and UV seams.
2. Bake and forced Unbake each preserve every binding, face index, corner and original UV.
3. Cancelling Unbake retains the edited UV and baked state.

## Verification
Run the focused CPU a126_material group against isolated project data where feasible, compare the failing baseline, check whitespace and changelog. Hub owns joined builds, editor stress and platform coverage. No device or live project work.

## Evidence
The win4 CPU group reproduced 11 failures in 480 checks. All four files became Paint variants during dialog frames through Editor::sync_material_asset_names. Use matching fixture stems and check creation. No product change required. MSVC compiled the full test translation unit and Clang syntax passed. Joined rerun belongs to Hub.
