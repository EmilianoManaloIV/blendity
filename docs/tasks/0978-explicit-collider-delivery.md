# 0978: Deliver explicit collider shapes to engine receivers

- **Status:** in review
- **Authorization:** Hub assignment for the owner's explicit collider and engine transfer request.
- **Requirements:** R-01, Q-01, Q-03, Q-04
- **Decisions:** ADR 0055, 0196 and 0203

## Goal

Send collision only for explicitly enabled shapes. Preserve primitive dimensions and trigger behavior on supported receivers. Clear stale generated collision when disabled or removed.

## Scope

Inspect the Live Link sender, engine adapters and collision export path. Keep manual receiver geometry. Use negotiated capabilities for trigger delivery and avoid converting unsupported triggers into solid mesh colliders. Leave scene model and simulation to the other workers.

## Likely files

src/editor/livelink.cpp, src/editor/world_kit.cpp, bridges/unreal/BlendityLiveLink and related Live Link tests.

## Acceptance criteria

1. Rendering a mesh alone does not enable collision. Explicit mesh collision remains available.
2. Primitive geometry and supported triggers survive delivery. Unsupported sensors do not become solids.
3. Disabling or removing the final explicit shape clears linked collision without deleting manual shapes.
4. A disabled single collider suppresses a coexisting compound on live updates and reconnect. Removing the single allows the enabled compound to resume.

## Tests and checks to run

Exercise normal, disabled and removed shapes, adapter replay and unsupported cases. Hub owns builds and engine runs. Validate fragments and whitespace locally.

## Risks and edge cases

Check both initial mesh rebuilds and incremental changes, coexisting manual primitives, unsupported transforms and legacy peers.

## Evidence

Isolated WSL C++17 sender harness using sender.cpp, wire.cpp and model.cpp passed 93 checks, including trigger transfer and retirement on unsupported receivers. tools/test_package_bridges.py passed both tests. The fragment check passed. The joined editor Live Link test, Unreal 5.8 build, replay and live session remain with the Hub.
