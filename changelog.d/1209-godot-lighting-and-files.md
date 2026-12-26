## 2026-12-26 (round 1209): Keep Godot probe placements and local bake guidance

**Asked:** Link native reflection and light probes and keep local Godot resources safe when reopening a scene.

**Changed (task 1209, ADR 0214)**
- Place negotiated probe groups as ordered LightmapProbe nodes. Reflect source X once and preserve local probe overrides on same-scene reconnect.
- Keep local LightmapGI data and save the local bake guidance with the linked scene. Rescue local descendants when a linked probe owner is removed.
- Stage, check or cancel validation of a manually baked LightmapGI resource from the Godot dock while Live Link is disconnected. Reject changes to staged scene inputs before accepting a bake. Restrict legacy image fallbacks and staged bake destinations to project-local file paths.

**Checked:** Static diff check. Godot runtime, save/reopen replay and joined renderer checks pending.

<!-- README -->
append:
- Godot Live Link places native light probes and keeps local LightmapGI data. See bridges/godot/README.md.
