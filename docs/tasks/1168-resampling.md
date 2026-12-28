# 1168: Resampling

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 013 belongs to image.
- **Requirements:** R-04, R-05, Q-03 through Q-06
- **Decisions:** Apply existing ADRs. Record any new architectural decision before implementation.
- **Implementation:** image worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Filter color in linear space, preserve transparent edges and masks, and normalize resized normals. Check cutouts and channel direction.

## Scope

Plan 013 covers resampling. Coordinate with 009 Image inspection, 010 Resolution presets. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/image/artist126`, `tests/artist126/image`, `stress/artist126/image`, `tools/artist126/image_checks`. Use only the relevant subset.

## Acceptance criteria

1. Filter color in linear space, preserve transparent edges and masks, and normalize resized normals. Check cutouts and channel direction.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Focused verification and files

src/image/artist126/a126_image_resize.h and .cpp, tests/artist126/image/a126_image_resize.cpp and shared test entry a126_image_tests.cpp. Use the v1 image contract published to Hub. Verify sRGB midpoint, transparent edge and cutout coverage, independent mask channels, normalized normal direction, HDR and transactional failure. Run the focused CPU suite on synthetic data. Hub owns joined checks, guide wiring and import measurements.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1168-resampling.md with the relevant guide changes under ADR 0123.

## Outcome

The image rounds passed 159 focused checks across 14 CPU tests on Windows with Clang C++17. The isolated harness linked the color conversion section of image.cpp. A separate 16,864-case sweep checked source preservation and linear lightmap averages. The Hub handoff records local revisions and independent review. Joined builds, artist-facing integration and measured imports on all four receivers remain pending.
