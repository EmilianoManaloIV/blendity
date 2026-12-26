# 1278: Isolate Unity replay lighting

- **Status:** integration
- **Authorization:** 049, 050, 096 Unity receiver compatibility
- **Requirements:** R-01, R-06, R-11, Q-03 through Q-06
- **Decisions:** Preserve the directional lighting guard.
- **Implementation:** Hub
- **PR:** Pending

## Goal

Make HDR page installation and scene reopen independent of prior atlas replay order.

## Scope

Unity package Tests/Editor/ReplayTests.cs and Editor/LiveLinkLightmaps.cs. Clean up abandoned bridge pages on scene close and retain protection of real local lighting.

## Acceptance criteria

Run the atlas Undo and pending HDR replay in the same process. Verify directional pages and mode survive a rejected import. Restore prior global lighting after scratch scenes close.

## Tests and checks to run

Check diff and replay Built-in and URP via Hub on disposable marked projects.

## Risks and edge cases

Unity shares lightmap slots across additive scenes. Preserve original settings even after a failed assertion and avoid changing settings for skipped tests.

## Documentation to update

changelog.d/1278-unity-replay-lighting.md

## Outcome

u376b logged the directional guard at the first chart after the atlas Undo replay.
1278b passed initial installation and directional rejection. The same guard fired inside RestorePages after closing and reopening the additive scene.
1278d restored the slot and texture, then scene activation reset the mode. The receiver corrects the mode only for a fully bridge-owned color atlas without a native lighting asset or running bake.

Unity 2022.3.22f1 Built-in EditMode replay on u376b passed 40 with 0 failed and 2 skipped (driver captures and graphics device). Evidence in D:/blab/p126/unity126a/trials/1278hdr1.xml and 1278hdr1.log. Atlas Undo, local directional rejection and pending HDR reopen all passed. URP and independent review remain with Hub.
