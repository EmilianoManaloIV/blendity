# 1495: Encode lightmap pages

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task I5 for local implementation
- **Requirements:** R-05, R-11, Q-03
- **Decisions:** ADR 0213 and 0226
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Encode lightmap pages as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for I5 is the behavior below. Dependencies include I3, C5.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/image/lightmap_export.h and .cpp, src/texture/artist126/a126_codec_convert.h and a126_codec_exr.cpp, tests/test_lightmap_export.cpp. I4 owns texture conversion, I6 owns sender wiring, Hub owns registration.

## Acceptance criteria
1. Test linear HDR and EXR options. Verify supported compression by decoding the output. Check bright highlights, shadow masks, directional channels and seams.
2. Return validated bottom-first BAP1 for linear HDR or top-first FLOAT EXR planes with I3 ZIP support. Permit uncompressed FLOAT only for local export. Preserve optional channels and reject unsupported compression, invalid pages and stale resolution limits without partial output or source changes.
3. Keep texture ZIP negotiation and the existing atlas protocol unchanged. Never silently quantize to HALF or mix adjacent chart borders.

## Tests and checks to run
Decode a synthetic directional four-light page with distinct chart borders across a ZIP block boundary. Check Full and Lite behavior in lightmap_export and regress existing codec and atlas groups in scratch. Run affected groups and relevant stress sections under hub coordination.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1495-i5-encode-lightmap-pages.md

## Approved repair for review finding 1
- Hub Settings offers compatible atlas choices. Resolve the connected engine and project at Send Scene Atlas.
- Carry settings from livelink_window.cpp through ll125_routing.h, ll125_bake_adapter.cpp and ll125_pages.* for both delta and complete transfers.
- In test_lightmap_export.cpp submit a 1024 page under a 512 limit, reject EXR for BAP1, and confirm no replacement is queued after an acknowledged bake.

## Outcome
Implemented in src/image/lightmap_export.cpp (export_lightmap) and the existing EXR codec.
tests/test_lightmap_export.cpp (test_lightmap_export) decodes BAP1 and uses OpenEXR FLOAT slices to check both compression modes.
Static checks only. The Hub must run the joined Full and Lite groups with I1, I3 and C6.
Both atlas routes use the resolved fields. EXR files need a separate file export caller. The submit regression awaits joined execution.
A C5 room bake and native import remain unverified.
