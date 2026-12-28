<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Godot 4.7.2 room shutdown diagnostics

Run from the checkout on **closed**, retained logs. Use one new directory per process group.

```powershell
$check = 'tools/artist126/hub/textures1418/check.py'
py -B $check single $p5b $p5c $p5d
py -B $check four $pilot
py -B -m unittest discover -s tests/artist126/textures1418 -v
```

The read-only check prints JSON per lifecycle with a log digest, process-local GL IDs and reported byte counts. Exit 1 flags leaks of any size. Exit 2 takes precedence for missing or unrecognized evidence, including extra output needing manual review. Exit 0 means only that all expected logs contain just the official ed1daf0bf Compatibility header. A truncated log can end there. Independently require the correct PID, completed barriers, normal exit, closed output and unchanged capture hashes. Keep room verification mandatory. The scanner does not modify its verdict or establish teardown success.

## Retained Windows observations

All nine logs use Godot 4.7.2, NVIDIA 610.88, RTX 4070 SUPER and Compatibility. The executable SHA-256 matches across receipts and launch.json. The three P5 receipt identity objects match in full, including the sender, source, probe and bridge. Each has the same 30,000 frame budget. The three saved file hashes match their respective receipts. Their offline and receipt hashes match persistence.json.

| Run | Live editor, reconnect and save | Offline reopen without client | Fresh connected final import without save |
| --- | --- | --- | --- |
| P5b | PID 20360, GL 481 and 482 | 55000 quiet | Not run |
| P5c | 11348 quiet | 28716 quiet | Not run |
| P5d | 53448 quiet | 45220 quiet | Not run |
| Four-editor 3559fcf4 | 46244 quiet | 31144 quiet | PID 26224, GL 475 and 476 |

Both affected logs report 349,524 bytes twice at lines 4–7. The two affected processes each consumed one world and four textures in their final sync. P5b 2.json and the pilot clean.result.json contain only 4×4 sampled material maps. P5b saved a ProceduralSkyMaterial and Sky. The fresh import reports an owned WorldEnvironment. Its name “clean” describes its starting project. It still connects to the sender. No empty-editor control exists in this set. Neither a save nor reconnect is required for this signature. A connected run alone does not reliably reproduce it.

## Why the owner is unresolved

- In the Godot 4.7.2 stable source, drivers/gles3/storage/utilities.cpp:70–88 reports remaining allocation records at shutdown. Release output omits their names. utilities.h:143–148 deletes a texture and removes its accounting record together.
- The strongest candidate is a sky. drivers/gles3/rasterizer_scene_gles3.h:832 defaults to 256. rasterizer_scene_gles3.cpp:600–640 allocates two cube maps in succession, labeled Sky radiance texture and Sky raw radiance texture. Each is charged one RGBA8 mip chain, 4 × (256² + 128² + … + 1²) = 349,524. The 699,048 total is accounting data, not measured VRAM. An ordinary 4×4 RGBA8 chain is 84 bytes. Sizes and adjacent IDs are clues, not allocation labels.
- editor/scene/3d/node_3d_editor_plugin.cpp:11145–11150 creates its own preview sky. The receiver in bridges/godot/addons/blendity_livelink/link_applier.gd:587–596,616–650 creates a scene-owned WorldEnvironment and assigns a Sky resource for a gradient. Neither origin is distinguished by the release log. scene/resources/sky.cpp:109–111 releases the RID on destruction. rasterizer_scene_gles3.cpp:4488–4492 and 526–535 release both allocation records.
- The probes call client.hold() before live exit. link_client.gd:83–125 disconnects and resets session state while preserving the applied scene. Godot owns the sky textures. No missing receiver-side GL free was demonstrated. Clearing the environment on disconnect could damage the saved room. Do not change product ownership or add delays to mask the diagnostic.

## Discriminating trial for a future Hub slot

Use disposable projects, new isolated profiles, the same official binary, renderer, driver, editor viewport and exit path, and a watchdog limited to the reserved slot. Predeclare three randomized blocks of the following arms. Stop on crash, timeout or loss of isolation. Mark incomplete blocks explicitly. No release or installation changes.

1. Start a blank 3D scene without the bridge, using only a minimal quit observer. Repeat with a native WorldEnvironment and procedural Sky created in the scene without the bridge.
2. Open the same final saved scene without the add-on. Compare with the offline probe and with the actual fresh connected import. Include the original live reconnect/save case. Preserve all original receipts and checks.
3. In separate diagnostic copies change only the **scene** sky radiance size from 256 to 128 before the first render, leaving the editor preview unchanged. Confirm the actual size, world path and rendered frames. Look for two 87,380-byte entries. Repeat with scene sky absent and ambient source set to color. Never count these modified scenes as acceptance.
4. Record process IDs, mode, frame counts, scene and sky instance IDs, RID, and weak references at application, hold, scene close and exit where available. Avoid retaining the observed resources. Compare immediate quit against explicitly closing the disposable scene after capture and observing two render frames. Keep complete separate logs, process exit status and hashes. A timing effect alone does not prove a fix.

A pair on the blank control establishes that the bridge is unnecessary for that reproduction. A pair tracking scene size in the bridge-free scene implicates native scene sky lifetime. A shift only in the linked arm warrants tracing surviving receiver references before changing code. If ambiguous, under a separate build grant trace allocation and free by sky RID and GL ID in a matching DEV_ENABLED engine, correlating preview and scene owners. DEV output uses labels, so inspect it separately. Require repeated before/after evidence and unchanged room checks before declaring a fix.
