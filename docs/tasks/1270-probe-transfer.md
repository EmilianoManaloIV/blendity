# 1270: Probe transfer

- **Status:** in review
- **Authorization:** Owner-approved 1.2.6 plan, Hub wiring.json round 1270.
- **Requirements:** brief.md Lighting and probes, tasks 1199â€“1201 and 1261.
- **Decisions:** ADR 0211 and 0214, existing session and radiometry contracts.
- **Implementation:** Planning task for cross-cutting sender and receiver integration.
- **PR:** Hub handles publication.

## Goal
Artists can add a Reflection Probe from Lighting and transfer compatible probes while preserving destination baking choices.

## Scope
- In scope are the shared hooks in requests/probes.md and probes.patch, including the Unity pending marker and Godot placement limits.
- Outside scope are new receiver capabilities, package installation and changes to bake scheduling.

## Likely files
- src/editor/editor.h, editor.cpp, lighting.cpp, panels.cpp, livelink.cpp, livelink_window.cpp and ll125/ll125_session.{h,cpp}.
- bridges/unity/com.blendity.livelink/Editor/LiveLinkLightVolumes.cs and focused tests under tests/artist126/probewire.

## Acceptance criteria
1. Lighting uses the existing creation command and blocks playback, baking and read-only sessions.
2. Bound peers get negotiated group replacements and retirements and compatible reflection captures. Legacy peers retain placement. Godot gets positions up to 4096 and local reflection capture. Invalid updates preserve previous data.
3. Engine suppresses cached samples, cubes and volume payloads. Policy changes wake comparison. Hybrid with no source and Engine request destination volume baking for verified peers. Preserve the linked scheduler and pending atlas checks.
4. Verify volume proof and capabilities before enhanced writes. Silent legacy readers retain delivery. Unity ignores flagged frames and a late verified hello triggers a targeted refresh after configuration. Clean pending owners on removal and disconnect, avoid repeated payload work on unchanged ticks.

## Tests and checks to run
- Focused CPU tests and isolated Windows C++17 syntax checks, fragment and whitespace audits. Hub runs a126_probes, a126_probewire, livelink and editor on Windows and Linux and full CI.
- No geometry stress applies. Hub checks mixed clients, UI events and package behavior on disposable scenes.

## Risks and edge cases
Undo, reload, inherited movement, clearing bakes, late or refused hello, policy revocation and duplicate delivery during sync.

## Documentation to update
- changelog.d/1270-probe-transfer.md with README entry and limits.

## Outcome
The 1199 group hooks and 1261 scheduler remain in place. Added editor proof storage, negotiated capture transfer, per-client volume routing and the Unity provisional frame guard. Builds discover both test groups through a126_groups.inc.
Independent test1270 added UI and mixed loopback scenarios in tests/artist126/probewire/a126_probewire_main.cpp. Windows syntax checks passed on the initial integration. An isolated harness exercised 10 producer route and policy checks and four capability binding checks. Full editor and receiver execution remains with Hub.

Review1270 requested active scene binding before enhanced volume configuration and payloads, and no retirement of undelivered Godot groups. Both fixes have loopback regression cases. The same independent reviewer approved the revised diff. Windows MSVC /Zs and Clang -fsyntax-only passed for lighting.cpp, editor.cpp, livelink_window.cpp, panels.cpp, livelink.cpp, ll125_session.cpp and the new tests, including a repeat on the three files revised after review. The routing harness compiled extracted volume_route and prefer_local_volume functions with the production protocol and capability modules. It did not run the editor. Shard self-test, fragment and whitespace checks passed. The widget baseline audit still flags Apply to Compatible and lists volume_groups without coverage outside this round. Baking and collaboration read-only guards require joined UI checks.
