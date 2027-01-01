# 1649-decal-recovery
- **Status:** in review
- **Authorization:** Owner requested remaining local decal stress, accessibility and VRChat verification. No PR or upload.
- **Decisions:** ADR 0251 and 0252
## Goal and acceptance
Hub owns build, registration, recovery faults, fixes and VRChat gallery. Verify capped faults, integrate Windows/Linux checks, test local client, retain scripts and update local builds with backup.
## Dependencies and test
Independent files against 1642–45. Hub owns shared files, hardware, builds and deployment. Scratch projects only. Report actual results, repro steps and unresolved gaps.
## Grid regression
The original 24 by 24 relief fixture exposed a discrepancy between x/n and (x+1)/n - 1/n on shared vertices. Scope includes src/image/decal_bake.cpp, tests/test_decal_material.cpp, tests/test_decal_editor.cpp. Preserve real overlap refusal and authored coordinates. Accept only float roundoff at the same mesh vertex. Keep UV-only transfers free of extra objects.
## Performance
The 65,536-face organic update took 1.66 s. In src/scene/decal_projection.cpp reject triangles wholly outside a planar projection before allocating polygons. Test crossing and excluded faces in tests/test_decal_geometry.cpp. Retain cylindrical and spherical paths.
## Evidence
src/image/decal_bake.cpp now distinguishes rounding at shared UV vertices from genuine overlap. src/scene/decal_projection.cpp skips triangles entirely outside planar projectors before allocating clip polygons. The organic mean update fell from 1657 to 476 ms in paired local stress runs. All 13 workloads had zero problems.

## Local results and limits
See local-build/verification/audit1649 for logs, gallery views, recordings and before/after stress reports. No publication.
- Windows Lite 10,032 and Full 10,017 checks with zero failures. Seven Linux decal groups passed 9,952 checks. Separate constrained memory and interrupted file write processes passed 30 checks each. The tests check saved bytes, image decode after reopening, no partial peer messages and a successful retry. A negative control using /bin/false failed the runner.
- The original relief fixture uses adjacent expressions for UVs. It previously left a wrapped mesh in place on conversion. The fixed sender passed save, movement and removal with that rounding present. The native receivers and VRChat used the matching curved control with exact corners captured before the final projection optimization. All four native receivers then passed a second replay of the final drift recording (audit1649/final). Both initial textures matched the VRChat control byte for byte. The VRChat client used only the control.
- Blender, Godot, Unity and Unreal verified curved movement and removal, including the restored plain material. Task 1648 separately checks all pixels on textured removal. Unreal logged three deferred texture warnings. No equivalent secondary UV, lighting or multichannel comparison across the four engines.
- Unity scratch gallery VRCDecal1649 used a curved wall and a relief panel. Wall and doorway probes passed. An initial SDK import exception cleared on refresh. The SDK showed zero alerts. Local Build & Test launched one Windows client. Both quadrant graphics were oriented correctly from spawn. Physical traversal and viewing angle checks in the client remain unconfirmed.
- First save for two stacked 4096 maps took 9134 ms. Repeat took 4.6 ms. This is still a costly first bake. Measurements are single local runs. See 1646 and 1647 for stress and access coverage. These are focused tests, not a full CI run.
- tools/test_coverage_map.py --check reported 402 entries, zero empty, 222 widgets and one widget without label-driven coverage. This metric does not verify accessibility. Windows chooser evidence is in picker.png.
- Installed Lite 2445FEDB and Full 552D3CD5 (SHA-256 prefixes) after test timestamps and backup verification. Both launched from the installed paths and produced screenshots. Rollback copies are in local-build/rollback/20261231-041410.
