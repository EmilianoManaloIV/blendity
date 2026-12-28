# 1265: Texture export integration

- **Status:** in review
- **Authorization:** Owner approved 1.2.6 plan, Hub wiring.json round 1265
- **Requirements:** R-04, R-05, Q-03 through Q-06
- **Decisions:** ADR 0226, ADR 0123
- **Implementation:** imagewire integration worker
- **PR:** Hub pending

## Goal
Let artists control transferred texture copies while preserving original pixels and existing mesh exports.

## Scope
Connect image and codec requests to project controls, PNG export and negotiated Live Link. Receiver advertising and revision reservations belong to other rounds.

## Likely files
src/render/canvas and texture_bake, src/scene/export, src/editor/editor, material settings and livelink, tests/artist126/imagewire.

## Acceptance criteria
1. Apply path-specific compression to baked and exported copies. Preserve tangent and UV handling and refuse conversion failures before replacing output.
2. Persist preset, edge, format and compression through project settings. Explain unsafe choices and require explicit compatible selection.
3. Prepare immutable original pixels according to binding and per-peer permissions for negotiated copies. Preserve legacy PNG limits. Refuse unsupported or stale transfers without changing accepted data.

## Tests and checks to run
Focused CPU codec, policy and exporter fixtures where linkable, changed translation units and diff checks. Hub owns joined builds, editor stress and receiver matrix.

## Risks and edge cases
Alpha, HDR, packed channels, mixed roles, reconnect, settings changes and missing receiver capabilities.

## Documentation to update
changelog.d/1265-texture-export.md

## Outcome
The independent tester added 45 checks in tests/artist126/imagewire. Initial MSVC failures led to named texture format storage in a126_settings_store.cpp. Focused CPU checks passed in reduced and optional library configurations. Joined editor and receiver tests remain with Hub.

The independent reviewer requested live binding checks and failure propagation. The revised sender checks live key, role, immutable session, revision and sampled source stamp including Texture::pixel_revision from build and mip refresh. Both export paths stop on encode errors and write_baked_textures converts all channels before writing. The second review approved Hub integration.

Focused Windows C++17 runs passed 336 checks reduced and 342 with PNG and OpenEXR. The CPU runner linked the exact extracted write_baked_textures function for the late-channel regression. MSVC syntax checks of the seven changed callers used a scratch overlay with missing components and probes headers plus joined scene.h and material.h. See build/imagewire/final*.log and Hub return 1265. Changelog and command sweep passed. The coverage audit flagged the existing volume_groups and Apply to Compatible controls outside this scope. Live transport, interactive UI, glTF destination fixtures, Linux, stress and receiver matrix await Hub verification.
