# 1209: Godot lighting and files

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 054 belongs to godot.
- **Requirements:** R-04, R-06, R-11, Q-03 through Q-06
- **Decisions:** ADR 0055 for the Live Link stream, ADR 0214 for light and probe values, ADR 0123 for documentation fragments.
- **Implementation:** godot worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Wire native reflection probes, resource paths and supported lightmap workflows. Test local rebake status and reopening saved scenes.

## Scope

Plan 054 covers godot lighting and files. Coordinate with 053 Godot scene bridge, 041 Lighting policies. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

Use existing ll125_lights feature lights v1 and probes=1, adding lighting126=1 only for negotiated probe_group bodies (Blendity world metres, optional 27-value SH rows). Negate X once as in legacy object placement. Accept up to 4,096 points per owner. Convert points to native LightmapProbe children in authored order and persist local LightmapGI bake guidance without altering existing bake data. Preserve local reflection and group overrides through save and reconnect. Rebuild generated unoverridden probes from the next complete sender snapshot and its lighting replay. Peer file fallbacks require canonical, unlinked project paths. Recheck the fresh project destination when accepting an explicitly staged native bake. Leave revision126 previews disabled.

## Likely files

`bridges/godot`, `tests/artist126/godot`, `stress/artist126/godot`, `tools/artist126/godot_checks`. Use only the relevant subset.

## Acceptance criteria

1. Same-scene reconnect keeps local GI nodes, probe overrides and the dock guidance after save/reopen. The first valid new-session reflection or group snapshot replaces only generated members without local overrides. Owner deletion or omission removes generated probes and rescues their local descendants under plain nodes, preserving their placement when the source hierarchy can be resolved.
2. Reject malformed, oversized, stale, unbound or ungated groups without removing the last accepted live group. Cover authored order, transformed owner coordinates, empty replacement and explicit retire. Existing LightmapGI data survives each case.
3. Validate safe project image fallbacks and a fresh `.lmbake` destination. The dock stages a saved copy after artist confirmation and static UV2 verification, checks the native bake after the artist runs it in Godot, and cancels validation. Scene changes and reconnect invalidate the pending check. Compare contributor geometry, transform and material, scene light and probe inputs, and LightmapGI settings at Stage and Check, allowing the expected `light_data` assignment. Reject stale inputs. Stage, check and cancel never start a bake or write resources. Verify the approved renderer matrix in isolated Godot projects when Hub schedules the runtime checks.

## Tests and checks to run

Exercise lighting.gd and the live import path with reflection boxes, probe group placement and local LightmapGI guidance. Check malformed replacement, local resources and saved-scene status in bridges/godot tests. Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1209-godot-lighting-and-files.md with the relevant guide changes under ADR 0123.

## Outcome

Production paths are `lighting.gd::ll125_receive`, `link_client.gd::receive`, `link_applier.gd::transfer_local`, `resource_paths.gd::safe_file`, and `plugin.gd::_stage_bake/_check_bake/_cancel_bake` calling `bake.gd::begin/finish/cancel` under the Godot add-on. Godot bridge replay and independent review follow this implementation. The Hub owns joined Godot/editor and renderer verification. Godot consumes native positions only. Incoming source SH and reflection samples cannot become Godot bake data.
