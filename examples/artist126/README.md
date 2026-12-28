<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Artist 1.2.6 room fixture

The public example is in [room](room/). Make a disposable copy before running editor checks or editing the assets. All artwork and geometry in this fixture are synthetic.

## Reproduce the project

From the repository root, target a directory that does not exist yet. For another run, use a different directory name. On Windows, use `py -3 -B` if `python` is unavailable.

```shell
python -B tools/artist126/room/a126_room_fixture.py prepare room-scratch
python -B tools/artist126/room/a126_room_fixture.py verify room-scratch
python -B -m unittest discover -s tests/artist126/room -v
```

The generator writes `room.scene`, `room.json` version 1, and the referenced material assets and PNGs. Resource paths are relative to the generated project root. Set `BLENDITY_PROJECT` to the absolute path of `room-scratch` and open `room-scratch/room.scene` in Blendity. Use a scratch `BLENDITY_TRASH` for destructive checks. Run `verify` on the original fixture before editing it. It checks the serialized scene and material records, the manifest, and the decoded PNG pixels. It accepts unrelated files. A failed check leaves files available for inspection. If preparation stops partway through, keep the partial directory for diagnosis and retry with a fresh directory name. `prepare` refuses existing destinations.

## Geometry and materials

**Editable Room** (10) is a native Blockout with a box room and a three-step stair beside the room. Change its child **Room Shell** (11) to exercise editable geometry. Delete **Staircase** (12) to compare the rebuilt room with and without the stair. Undo should restore the stair. The handmade ramp (30) is a closed six-vertex, five-face mesh with one material slot. Select it for Edit Mode or use it as a source mesh for a Blockout mesh piece.

**Baked Room** (20) is the same room shifted 12 m along X, with its own mesh, a `BlockoutBaked` record and a disabled **Blockout Pieces** holder (21). The holder contains the reversible source pieces, **Baked Room Shell** (22) and **Baked Staircase** (23). Both rooms initially have a trailing empty material slot at index 5, unused by every face. Editable rebuilds may reorder faces and refresh material slots. Compare faces by their surface and UVs after a rebuild.

The serialized meshes each have 32 vertices and 22 faces. Face and slot indices are zero-based.

| Face index | Surface | Slot | Material |
|---|---|---|---|
| 0–5 | Outside shell | 3 | Room Exterior |
| 6 | Interior floor | 0 | Floor |
| 7 | Interior ceiling | 2 | Office Ceiling |
| 8–11 | Interior walls | 1 | Room Walls or Room Walls Copy |
| 12–21 | Staircase | 4 | Stair Finish |

The ceiling and walls use two different files named `albedo.png` under the `ceiling` and `wall` subdirectories of `Assets/room`. The two wall materials reference the same wall albedo, normal and roughness paths. The normal and roughness maps are marked as non-color data.

## Compare the cameras

Open the generated scene and wait for the Editable Room's Blockout build to finish. Render the named **Editable Room Camera** (40) and **Baked Room Camera** (41) at 640 × 360 using the scene's Standard view transform. Set each as the active camera for its capture. Their identical camera settings and room-relative positions put the same ceiling texels at the following screen locations. The left and top of both the rendered frame and the source PNG are zero. Sample the interior of each texel and compare its color orientation between cameras. The RGB values below are source texels. Compare the expected dominant channels in the rendered pixels.

| Screen XY | PNG XY | Source RGB |
|---|---|---|
| (309, 118) | (0, 0) | (240, 30, 22), red |
| (246, 118) | (3, 0) | (29, 210, 48), green |
| (307, 78) | (0, 3) | (35, 65, 236), blue |
| (229, 78) | (3, 3) | (242, 211, 25), yellow |

The ceiling UVs repeat once per metre, with U along −X and V along +Z. Their offset is zero. Use the four markers to spot a flipped or rotated map, or an albedo mix-up between the wall and ceiling. For a missing-map check, remove the generated ceiling albedo in a spare copy and run `verify` again. It should exit with status 1 and identify the missing file.
