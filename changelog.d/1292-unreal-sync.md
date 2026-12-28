## 2026-12-26 (round 1292): Pair Unreal live previews with a saved project

**Asked:** Show temporary mesh and texture edits safely and protect destination removals.

**Changed (task 1292)**
- Match an explicit project, branch and scene with the current peer and session. Preserve legacy exact delivery for unpaired projects.
- Display temporary meshes and PNG maps on a separate transient component. Check owner, material token, slot, channel and bytes before replacing generated maps.
- Track live inventory and revision barriers under Saved. Offer Restore or Unlink for missing previews. Automatic restore needs both ends to opt in. Two-way requests retain protection and leave the source untouched.

**Checked:** Standalone C++17 receiver tests passed 90 checks each on MSVC and Clang. The sender adapter probe passed eleven checks including negotiated hello, inventory, preview, final, delete and restore. Unreal compilation, ProjectSync126 automation, live rendering, restart and timing await Hub verification.

<!-- README -->
after: Unreal Live Link queues native box reflection captures and preserves saved material slots across mesh LODs (round 1207).
For paired Unreal Live Link, put the saved workspace pairing code alone on the first line of `Saved/BlendityPair126.txt` in the Unreal project before connecting. Add `automatic` on a second line only to allow the sender's automatic restore mode. Otherwise use **Restore all missing paired previews** or **Unlink all missing paired previews** in Live Link. Two-way mode preserves the source. Reopen the level before changing pairing. Saved baked copies remain separate.

<!-- docs/ARCHITECTURE.md -->
after: | Unreal `PlaceBox`, `ApplyLighting`, `BlendityStaticAssets::Save` and `BlendityBake::Qualify`
| Unreal live pairing | `BlendityProjectWire.h` checks local scope, session and revisions. `FBlendityProjectSync` tracks live inventory under Saved/Blendity126 and isolates display components from exact meshes and material caches. |
