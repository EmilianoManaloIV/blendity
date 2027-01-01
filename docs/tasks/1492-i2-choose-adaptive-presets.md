# 1492: Choose adaptive presets

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task I2 for local implementation
- **Requirements:** Q-03
- **Decisions:** none needed
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Preview maximum texture and lightmap long edges for the named destination and explicit build target. Keep manual fields and project data intact.

## Scope
- In scope for I2 is the behavior below. Uses C6 link127::Report, I1 export_preferences::Preferences and I3 image_export::receiver for texture ceilings.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/image/export_presets.h, src/image/export_presets.cpp and tests/test_export_presets.cpp. The Hub owns registration and integration with I8.

## Acceptance criteria
1. Compare desktop, standalone VR and mobile targets. Show the target and proposed limits. A missing target must not silently reduce image quality.
2. Preserve existing project data and unaffected behavior.

## Tests and checks to run
- Compare desktop (4096/2048), standalone VR (2048/1024) and mobile (1024/512) in pixels for textures/lightmaps. These are suggested budgets, not device limits. Recognize H3 android and ios as mobile and Quest as standalone VR.
- Respect the texture126 compatibility ceiling from artist126::imagewire::receiver and C6 edge opt-ins. Recommend lightmap page sizes independently for atlas receivers. Leave format and compression empty for I1 inheritance.
- Test missing, unknown and changed targets, absent capabilities and repeat previews. Show the destination, target and proposed limits or a reason to keep settings. Do not write settings or authorize a transfer.
- Run export_presets and editor under Hub coordination. No geometry stress applies.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1492-i2-choose-adaptive-presets.md

## Outcome
Implemented export_presets::propose and three test cases in test_export_presets(). Static contract checks and py tools/dev/changelog.py check passed. Hub registration, I8 display, standalone VR target selection and joined execution remain open.
