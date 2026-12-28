## 2026-12-25 (round 1278): Isolate Unity replay lighting

**Asked:** Investigate a blocked HDR page after atlas Undo in the Unity replay suite.

**Fixed (task 1278)**
- Closing a Unity scene releases unused trailing Live Link lightmaps so they cannot block HDR page restoration on immediate reopen. Shared pages and native directional maps remain protected.
- Activating a reopened scene restores color-only mode when Live Link owns every lightmap slot and there is no native lighting asset or active bake.
- Replay teardown restores the original lightmap array and mode after closing its additive scene. A separate replay checks that a color page cannot replace local directional lighting.

**Checked:** Unity 2022.3.22f1 Built-in replay passed 40 tests, including HDR reopen and directional protection. Two tests required separate driver captures or graphics hardware. URP rerun pending.
