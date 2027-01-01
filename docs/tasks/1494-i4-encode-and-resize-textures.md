# 1494: Encode and resize textures

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task I4 for local implementation
- **Requirements:** Q-03
- **Decisions:** ADR 0226 (existing immutable texture encoding)
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Encode and resize textures as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for I4 is the behavior below. Dependencies include I3.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/image/texture_export.h and .cpp, tests/test_texture_export.cpp and the matching fragment. Hub owns registration and transport. Reuse I1 resolved fields, I3 support checks, existing role-aware resizing and codec settings. I5 owns lightmap pages.

## Acceptance criteria
1. Verify original and custom sizes, aspect ratio, color space, normal maps, transparency, PNG effort and JPEG quality with known samples.
2. Preserve source pixels on repeated calls and refuse invalid data, unsupported sizes and unapproved loss without bytes.
3. Treat original as exact, auto as receiver-limited and numeric settings as long-edge caps without upscaling. Use 0..100 compression per existing texture settings. Decode emitted copies to compare pixels and inspect JPEG quantization.

## Tests and checks to run
Exercise the acceptance case and a failure path in scratch. Run affected groups and relevant stress sections under hub coordination.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1494-i4-encode-and-resize-textures.md

## Outcome
Implemented image_export::export_texture and six tests in test_texture_export.cpp. Reuse artist126::image::resolve and resize, codec::png_level and I3 check/encode. ZIP FLOAT EXR requires automatic compression. py tools/dev/changelog.py check passed (471 fragments). Independent arithmetic matched expected 2x3, 188 sRGB, 218 normal XY and 255/16/1 JPEG steps. No native execution yet. Hub to join I1, I3 and C6, register texture_export, run the group and editor on Full/Lite Windows and Linux and connect the export caller. See C:/blab/p127/returns/I4.md.