# 0836: Unity Live Link baked lightmaps

- **Status:** in review
- **Authorization:** Owner assignment for project workflow and architecture improvements, 2026-12-19.
- **Requirements:** R-05, R-06, R-11
- **Decisions:** ADR 0183
- **Implementation:** Dedicated workstream, separate test engineer and independent review. Hub joins shared files.
- **PR:** [#544](https://github.com/EmilianoManaloIV/blendity/pull/544)

## Goal
Transfer completed Blendity lightmap bakes and their matching renderer UVs to Unity, apply them automatically and persist them under Assets/Blendity Live Link/Lightmaps.

## Scope
Capability gate new messages. Transfer bounded HDR data and correct secondary UVs for matching geometry. Preserve unrelated Unity data. Handle rebake, reconnect, stale geometry, removal and save/reopen. Keep unrelated tools and project data intact.

## Likely files
src/editor/livelink* and lighting completion hooks, bridges/unity, tests/test_livelink.cpp, docs/LIVELINK.md. Coordinate editor entry points and Learn with the Hub.

## Acceptance criteria
1. Transfer completed Blendity lightmap bakes and their matching renderer UVs to Unity, apply them automatically and persist them under Assets/Blendity Live Link/Lightmaps.
2. Capability gate new messages. Transfer bounded HDR data and correct secondary UVs for matching geometry. Preserve unrelated Unity data. Handle rebake, reconnect, stale geometry, removal and save/reopen.
3. Exercise a genuine bake through sender and Unity receiver. Check UV correspondence, HDR values, renderer assignment, file reuse, unrelated slots, stale input and reopening.

## Tests and checks to run
Exercise a genuine bake through sender and Unity receiver. Check UV correspondence, HDR values, renderer assignment, file reuse, unrelated slots, stale input and reopening. Run the affected groups and editor on Windows and Linux, the full suite in CI and relevant geometry stress with a baseline. Use disposable projects.

## Risks and edge cases
Asynchronous bake and mesh data can arrive out of order. Refuse mismatched data. Keep all Unity asset writes on its editor thread.

## Documentation to update
ADR 0183, Learn, user instructions and changelog.d/0836-live-link-lightmaps.md with the README section under ADR 0123.

## Outcome
The 1.2.0 bridge advertises `lightmaps`. `Editor::livelink_tick` supplies completed Blendity data.
`Link::Impl::lightmaps` checks the evaluated geometry and placement and fences each worker mesh with a binding.
The GLB exporter follows the baker's exact render-triangle corners through winding, material and UV splits.
`LiveLinkLightmaps.cs` stores immutable linear colour pages and the saved link restores only the matching mesh,
UV2 chart and transform. See [the Unity guide](../../bridges/unity/README.md#bring-in-baked-lighting) for limits.

The Windows RTC Live Link group passed 467 checks. A separate packet capture through tests/test_livelink.cpp passed 74 checks. In Unity 2022.3.22f1 and 6000.6.7f1, tests/unity_livelink_bake replayed native packets into disposable scenes. Both editors verified the saved UV2 mapping, texture data, renderer assignment, reopen, rejection of stale data and preservation of Unity-owned lighting.

With the Built-in renderer, the linked surface measured 2.436 with the sun enabled and disabled. Forcing realtime illumination raised it to 6.270. A dynamic control measured 3.834 with the sun and zero without it. Clearing restored realtime lighting. The graphics checks used replayed packets. A simultaneous cross-machine session and URP/HDRP rendering remain unverified.
