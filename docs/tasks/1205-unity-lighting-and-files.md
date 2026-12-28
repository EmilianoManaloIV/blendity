# 1205: Unity lighting and files

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 050 belongs to unity.
- **Requirements:** R-04, R-06, R-11, Q-03 through Q-06
- **Decisions:** Apply existing ADRs. Record any new architectural decision before implementation.
- **Implementation:** unity worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Apply supported probes, VRChat volumes and maps. Verify scene reload, package refresh and managed asset paths in Built-in, URP and HDRP.

## Scope

Plan 050 covers unity lighting and files. Coordinate with 049 Unity scene bridge, 041 Lighting policies. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`bridges/unity`, `tests/artist126/unity`, `stress/artist126/unity`, `tools/artist126/unity_checks`. Use only the relevant subset.

## Acceptance criteria

1. Apply supported probes, VRChat volumes and maps. Verify scene reload, package refresh and managed asset paths in Built-in, URP and HDRP.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1205-unity-lighting-and-files.md with the relevant guide changes under ADR 0123.

## Outcome

Editor/LiveLinkLightVolumes.cs receives group snapshots through LiveLinkWorld.Receive1094. Tests/Editor/BulkTests.cs covers position conversion, edits, retirement, SH and rejected updates. Native deringing is a toggle. Preview applies Hanning or Lanczos per src/render/probe_sh.h::window_factors. The existing single-layout preview requires a matching Unity bake. Independent review, engine checks and joined verification pending.

### Unity checks
Use the Unity package Editor/LiveLinkWorld.cs, LiveLinkLightmaps.cs, LiveLinkLightVolumes.cs and associated helpers and Tests/Editor. Check native positions and influence, compatible and unavailable package states, stale map retention and generated file identity after reconnect. Keep legacy messages working. Hub reserves pipeline, reload, package and stress runs.

Consume samples/probes.md probe_group inside ll125_lights. Advertise lighting126=1 with probes=1 and lights=1 only when supported. Persist exact generated LightProbeGroup ownership on BlendityLink. Convert authored world coordinates to local and preserve user overrides. Validate finite SH samples and settings before mutation. Check red.sim.lightvolumes 3.0.1 package and API compatibility before offering volumes126. Legacy map failures must preserve previous complete data. Test malformed and stale replacements.
The independent test engineer added two reload cases in BulkTests.cs and identified a stale binding after rejected page dimensions. ReadPage now retires pending bindings before validation while retaining installed lighting. ReplayTests.cs checks saved HDR pages, stale tokens, path and GUID reuse and an absent volume package. LiveLinkLightVolumes.cs verifies package version, writer, owner, transform, grid, bake settings and backup success. ADR 0097 keeps the baked rotation independent from the current pose. Reuse requires matching rotation as well as CRC. A changed transform requires a new configuration before baking.

Reviewer lighting_review approved after fixes to validate settings before mutation and to revoke delayed bakes under local baking. The group partial was consolidated with the existing probe handlers after review. Standalone ReplayCheck passed 70 recorded messages including one volume configuration and bake, malformed settings, local bake selection, invalid rotation, fractional grid, CRC mismatch and a non-finite channel. Roslyn compiled production and focused Editor tests against Unity 2022.3.22f1 and 6000.6.7f1 assemblies without optional package defines, using bundled NUnit, an attribute stand-in for UnityTest and excluding AutoConnectTests. Metadata, manifest and changelog checks passed. Unity execution, actual package refresh, render pipelines, native reload, stress and joined acceptance are reserved for Hub. HDRP color page, directional and mask import remain unsupported under NativeBake.ImportIssue.
