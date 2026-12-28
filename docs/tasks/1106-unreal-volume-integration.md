# 1106: Unreal volume integration

- **Status:** in review
- **Authorization:** owner-approved 1.2.5 plan, Hub brief 1106 at 439a18a3
- **Requirements:** R-05 and R-10 local camera effects, R-06 persistence, R-11 preserve local lighting, Q-03 through Q-06 tests, bounded runtime work and transactional bake
- **Decisions:** ADR 0209, 1070 spatial contract (proposed 0218)
- **Implementation:** Unreal receiver worker
- **PR:** Hub stack pending

## Goal
Bind explicitly baked volume groups to trusted local game handlers and suspend them during cell unload.

## Scope
Extend the runtime actor and its Blueprint surface. Keep VG1, preview isolation, legacy local bindings, independent collision and project settings intact. Local handlers own asset selection, priority composition and restoration.

## Likely files
- bridges/unreal/BlendityLiveLink/Source/BlendityVolumes/Public/BlendityVolumeGroup.h and Private/BlendityVolumeGroup.cpp
- tools/ll125/tests/1106/

## Acceptance criteria
1. Pinned bindings require one enabled local match for group and effective profile including typed fields. Reject drift, duplicates and missing handlers.
2. Route actor streaming and navigation, camera weather and water, listener audio and camera post processing. Preserve one visit across member seams. Deliver cancellation or zero weight when retiring active effects.
3. No preview actions or new callbacks while unloaded. Restore queries after load and retain destination bindings across bake and restart.

## Tests and checks to run
CPU contract and runtime automation, existing bake tests, then Hub Unreal cook and two offline launches. Check native overlaps, actor ordering, disable, unload, re-entry, missing handler, unrelated data and stress on joined build.

## Risks and edge cases
Callbacks can end play. Legacy projects use purpose/key/version only. Pinned mode must never fall through to those bindings. Equivalent differently serialized fields may require local reapproval.

## Documentation to update
changelog.d/1106-unreal-volume-integration.md with README and architecture sections.

## Outcome
Four independent source checks pass with py -B tools/ll125/tests/1106/test_volume_contract.py -v. Run Blendity.LiveLink.PinnedVolumes and Blendity.LiveLink.VolumeBake on the joined Unreal build. Cook, native event traces, offline restart, performance, CI and publication remain with Hub.
