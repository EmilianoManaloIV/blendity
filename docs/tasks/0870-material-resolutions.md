# 0870: Inspect native texture sizes before saving

- **Status:** in review
- **Authorization:** owner-approved studio pass assigned by Hub on 0af31dcc
- **Requirements:** R-04
- **Decisions:** ADR 0189 and ADR 0195
- **Implementation:** project implementer
- **PR:** [#548](https://github.com/EmilianoManaloIV/blendity/pull/548)

## Goal
Choose an available native PNG resolution without guessing transfer size or changing an existing import.

## Scope
Bounded native 1K, 2K and 4K material maps. Admit 8K only with safe resource estimates. No synthetic resizes or conversion of normal conventions.

## Likely files
- src/editor/online_materials.cpp and online_materials.h
- tests/test_online_materials.cpp and docs/guides/online-materials.md

## Acceptance criteria
1. Only offered and budgeted options enable download. Report native pixels when known, otherwise identify the unknown dimension. Show transfer size or unknown.
2. Reject inconsistent map dimensions, corrupt data, changed sizes, cancellation and inadequate memory before publication.
3. Keep color in sRGB and GL normals, roughness and metalness as data. Reopen old and new imports offline without replacement.

## Tests and checks to run
Hub runs BLENDITY_TEST_FILTER=0870, affected online materials and editor groups on Windows and Linux, editor stress and CI per ADR 0134. Use disposable projects with fake provider replies. Any live trial is separate and opt-in.

## Risks and edge cases
Untrusted metadata, changing catalog format, provider limits, low RAM, redirected folders, interrupted transfers, repeated imports, narrow panels and disabled curl.

## Documentation to update
docs/guides/online-materials.md, changelog.d/0870-material-resolutions.md and ADR 0195.

## Outcome
Implementation in [online_materials.cpp](../../src/editor/online_materials.cpp) uses native PNG offers, sequential map checks and conservative worker memory admission in fits_memory. Current Windows headroom uses available physical and commit memory. Linux uses MemAvailable and visible unified cgroup limits. The fallback caps its estimate at 1 GiB. This is a best-effort estimate, not a reservation. Compressed size and dimension caps still apply.

[ambientCG v3 metadata](https://ambientcg.com/api/v3/assets?type=material&q=Wood099&limit=1&offset=0&include=downloads,thumbnails) supplied package sizes and variant names. [Poly Haven file metadata](https://api.polyhaven.com/files/concrete_floor_01) supplied per-map sizes and variant names. The importer labels an unknown short edge before decoding. [Offline tests](../../tests/test_online_materials.cpp) reopen both a material and texture by path and check exact prior bytes after another save.

Hub restart fixture: save two different variants in a scratch project. Quit and reopen with network unavailable. Inspect both .mat assets, maps and Source.txt. Compare their hashes to the first session. No provider action or scene assignment should occur on reopen. Process restart, native execution and final review pending.
### Review regression
Keep PNG transparency keys on native grayscale and truecolor images. Reopen a saved Commons image and check both keyed and opaque pixels. Reject malformed or repeated transparency chunks before publishing a file.

### Process restart

A Windows probe linked against the 44891412 full-library objects saved two synthetic Poly Haven variants through the native acquisition path using a local provider fixture. A fresh reader process used the native material and image loaders with no provider calls. It decoded four maps per variant at 1024 by 256 and 2048 by 512, checked color roles and source records, and matched all twelve SHA-256 values for eight maps, two materials and two source files. This verifies local reads across a process boundary. The fixture did not contact a provider or relaunch the graphical editor.
