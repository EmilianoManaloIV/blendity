# 1536: Build the local 1.2.7 distribution

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task Q6 for local implementation
- **Requirements:** Q-03
- **Decisions:** none needed
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Build the local 1.2.7 distribution as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for Q6 is the behavior below. Dependencies include Q5.
- Exclude publication, deployment and unrelated changes.

## Likely files
- VERSION, packaging/windows/blendity.iss, four bridge descriptors and discovery constants, Blender bl_info, tools/test_package_bridges.py, tests/test_livelink.cpp, tools/verification/package127_windows.py and tests/test_package127_windows.py. Hub merges overlapping bridge and receiver hunks. Keep historical qualification fixtures pinned.

## Acceptance criteria
1. Use a clean pinned source snapshot for Windows Full and Lite, package all four bridges, runtime libraries, licenses, shaders and help. Verify version, file list, hashes and both launches in isolation.
2. Preserve existing project data and unaffected behavior.
3. Count an isolated launch only with a complete 1024 x 768 RGB PNG, including valid chunk checksums, compressed image data and all scanlines. Retain the independent truncated-frame regression.

## Tests and checks to run
Run offline bridge inventory and package tests including mismatched versions, missing runtime, invalid shaders, altered bytes and isolated launch failures. With a Hub slot after Q5, materialize the approved Git tree into fresh Full and Lite roots, run build.bat release app and verify installed-style files against sources, all five archives, and two separate headless PNG launches. Pass verified.json and windows/ to Q7 only after success. Hub runs livelink and editor groups. No geometry stress applies.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1536-q6-build-the-local-1-2-7-distribution.md

## Outcome
On base 5e67f8624, VERSION and four discovery labels and descriptors identify 1.2.7. The Unreal numeric revision is 7. Existing wire capabilities and historical 1.2.6 trials retain their versions. The current Unreal hello assertion in tests/test_livelink.cpp follows kBridgeVersion.

Run from the combined repository root with Python 3.11 or later after Q5 approval and Hub allocation of the Windows build and GPU slot.

    py -3 -B tools/verification/package127_windows.py PIN NEW_SCRATCH --review REVIEW.json --libs WINDOWS_X64 --rtc RTC_SDK --ocio COLORMANAGEMENT

PIN is the full Git tree or commit ID checked by review127.audit. Use a fresh short scratch path outside the checkout. reviewed_sources checks both copies against the reviewed digest. build uses build.bat release app, forces Lite without libraries, and checks Full shader compilation directly because the batch file permits failed warmup. assemble uses vg124.install.rehearse.expected_files and artist126.installer.rehearse.inventory with the current four bridge versions. launch checks a headless frame in a separate profile per binary. Lite runs alone with --no-libs. Pass windows/ and verified.json files to Q7. Keep archives/, build logs and run directories as evidence.

Offline checks passed with py -3 -B tests/test_package127_windows.py (8) and py -3 -B tools/test_package_bridges.py (4). The joined bridge packaging command produced five 1.2.7 archives on the isolated Q6 sources. A three-file copy trial with Q5 snapshot matched both copies and detected changed VERSION bytes. The isolated checkout lacks C8 docs/testing/ownership127.csv and cannot pass Q5 audit. Combined review, Windows builds, native launches, livelink and editor groups, and independent verification remain with the Hub. No delivery or installation performed.
Independent repair retained test_truncated_png_with_correct_dimensions_is_not_a_launch. It reproduced acceptance without IDAT before the fix. launch now uses tools/dev/bench_render_0629.py check_png for the 8-bit RGB format written by src/app/main.cpp headless and src/render/canvas.cpp encode_png. Both flavors accepted complete synthetic frames and rejected valid-CRC compressed frames one byte short. This is offline evidence only.

On a disposable copy of the joined verify bridge files, the four Unity metadata corrections from tools/unity_meta.py restored the package tests. The stricter package_bridges.py --joined check still needs Godot-generated managed_geometry.gd.uid and native_references.gd.uid from A3 and A7. The Hub received the Unity patch and the remaining dependency.
