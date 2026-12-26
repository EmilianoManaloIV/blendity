# 1101: Unreal material translation

- **Status:** in review
- **Authorization:** approved 1.2.5 dispatch 1101 at 439a18a3
- **Requirements:** R-05 PBR preview, R-11 emission and masks for lighting comparisons, Q-03 tests, Q-04/Q-06 reuse generated resources on updates, Q-05 leave native edits intact. R-06 file IO and R-10 camera processing unchanged.
- **Decisions:** surface contract 0215 (pending integration), ADR 0123, 0134
- **Implementation:** 1101
- **PR:** Hub stack

## Goal
Preview linked PBR materials on Unreal meshes and retain local edits across resends.

## Scope
Transient editor instances and channel conversion only. 1099 owns dispatch and slot protection. Durable assets, light baking and wire negotiation belong to adjacent tasks.

## Likely files
- bridges/unreal/BlendityLiveLink/Source/BlendityLiveLink/Private/LinkMaterials.cpp
- tools/ll125/tests/1101/

## Acceptance criteria
1. Generate ORM in RGB order, convert tangent Y once, preserve emissive intensity, alpha mode and tiling.
2. Keep previous preview on unsupported input. Keep custom parents and locally changed parameters on replay.
3. Compare repeated boundaries and grazing light on joined assets. Keep legacy messages usable.

## Tests and checks to run
Run small CPU fixtures for channels, rejection and replay. Hub runs Unreal automation, grazing capture, reconnect, responsiveness and platform gates.

## Risks and edge cases
Texture arrival order, packed channel selection, sampler colour spaces and differing UV transforms. Report unsupported detail and seam inputs.

## Documentation to update
changelog.d/1101-unreal-material-translation.md

## Outcome
Independent test engineer derived the cases before source inspection. Four CPU reference and graph checks passed with py -3 tools/ll125/tests/1101/test_preview.py. Review prompted fixes for late legacy textures, gray fallback upgrades and small local vector edits. Rechecked the CPU cases and JSON fixtures. The Unreal automation case Blendity.LiveLink.Surface exercises the translator directly. Run it alongside Blendity.LiveLink.Replay on the joined receiver before accepting.

This adapter consumes legacy glTF and named maps plus an optional surface descriptor. Its common UV0 transform uses scale and offset. Bake separate transforms, detail, displacement and contact blending first. Linear scalar maps must share resolution and fit 16,777,216 pixels. A changed parent or parameter retains the whole instance. The instance is transient. Slot protection depends on 1099. Packing currently scans masks on the game thread, including factor resends. Measure large-map frame time and temporary storage before signoff.

Joined checks remain for 1067 (3a3abe71), 1080 (7ddb26c0), 1099 and the agreed 1071 sender envelope. Verify request ordering, custom slot parents and parameter overrides across reconnect, grazing-light seams and 1138 ORM bytes 51/102/204. No rendered, persistence, performance or platform result is claimed.
