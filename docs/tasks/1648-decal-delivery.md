# 1648-decal-delivery
- **Status:** in review
- **Authorization:** Owner requested remaining local decal stress, accessibility and VRChat verification. No PR or upload.
- **Requirements:** Task 1642 H2 and H3 receiver checks for synthetic geometry.
- **Decisions:** ADR 0251 and 0252
- **Implementation:** Implementer, local verification.
- **PR:** Local work only.

## Goal and acceptance
Native delivery. Own tools/verification/decal127/complex.py and new supporting scripts there only. Extend existing synthetic bent fixture for complex geometry including architectural and organic shapes and run native Blender/Godot/Unity/Unreal replays. Use existing scratch harness and isolated copies, no VRChat or open project interactions.

## Dependencies and test
Independent files against 1642 through 1645. Hub owns shared files, hardware, builds and deployment. Scratch projects only. Report actual results, repro steps and unresolved gaps.

## Evidence

From the repository root, choose a new wire directory under an existing scratch root. Use the native executables from tools/verification/native127_runtimes.ps1. The Unreal step requires a prepared disposable Lobby project with the 1640 automation test.

    py -B tools/verification/decal127/complex.py <wire>
    py -B tools/verification/decal127/native.py blender <blender.exe> <scratch> <wire> --headless
    py -B tools/verification/decal127/native.py godot <godot_console.exe> <scratch> <wire> --headless
    py -B tools/verification/decal127/native.py unity <Unity.exe> <scratch> <wire> --headless
    py -B tools/verification/decal127/rebuild_ue.py <UnrealEditor-Cmd.exe> <scratch/Lobby/Lobby.uproject> <wire>

## Outcome

The corrected synthetic wire in C:/bdwork/native/complex1648b carries 14 placement, three move and two removal frames. The 380-triangle wall has an open doorway and a bent lintel. The wrapped overlay moves up 0.25 m, increasing coverage from 192 to 216 triangles. The first fixture used the original height after moving. The corrected fixture samples the new wall height and clips against the opening. A separate GLB read confirmed all 576 initial and 648 moved overlay vertices sit 2 mm above the matching wall positions along Z within 0.000001 m. The 512-triangle folded patch receives a replacement base map. Both hosts have secondary UV data in the wire.

All four headless replays passed. Evidence paths below are relative to C:/bdwork/native.

- Blender 5.2.2 saw the expected overlay and patch triangle counts, changed host pixels and reopened the saved host after removal. native1640-sfo3fjpz/blender/native.log.
- Godot 4.7.2 passed 37 checks including mesh UV presence, material transparency, movement, changed pixels and reopening. native1640-wevb561e/godot/native.log.
- Unity 2022.3.22f1 passed DecalReplay1640, including overlay mesh GUID retention, alpha range, absence of an overlay collider, changed host pixels and removal. native1640-xv8iejqq/unity/result.xml.
- Unreal 5.8.4 passed DecalReceiver1640 with zero errors and three warnings about the legacy preview awaiting a compatible texture. The socket test reported the expected triangle counts and blend modes for the overlay and patch. ue/replay-wmt5jn_k/report/index.json and ue/replay-wmt5jn_k/test.log.

## Textured restoration

The hub extended 1648 to check the host material after removal in all four receivers. capture.py follows the final material slot and recognizes the synthetic original by matching its PNG against fixture.py. The observers checked all 64 pixels of the original 8 by 8 texture for RGBA (40, 40, 60, 255), white tint, opaque mode, metallic 0.2 and roughness 0.6. The untextured path remains available for the separate real capture in 1649.

- Blender initially failed the new pixel assertion because it read normalized sRGB values from a packed byte image. The diagnostic in native1640-yqhphk3h/blender/probe.log confirmed the representation. The corrected check passed on removal and after reopening in native1640-bjs3xcm_/blender/native.log.
- Godot passed 179 checks including the restored material and pixels before and after reopening in native1640-gze75b23/godot/native.log.
- Unity passed one EditMode case in native1640-4cnbv4gi/unity/result.xml.
- Unreal rebuilt the scratch observer in ue/build-l113zeab/build.log. The socket test passed with three deferred texture warnings and zero errors in ue/replay-i8jmcknk/report/index.json. The restored factors appear in ue/replay-i8jmcknk/test.log.

Unity and Unreal checked the live material after removal. Comparable camera views, lighting, secondary UV fidelity in the receivers, other material channels and collision behavior remain open. The round used native replays without timed stress or application changes.
