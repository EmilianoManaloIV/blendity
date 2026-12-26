# 1171: Export and reuse

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 016 belongs to codec.
- **Requirements:** R-04, R-05, Q-03 through Q-06
- **Decisions:** ADR 0226, ADR 0123.
- **Implementation:** codec worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Share settings across export, baking and Live Link. Reuse identical conversions, invalidate changed settings and verify untouched source hashes.

## Scope

Plan 016 covers export and reuse. Coordinate with 014 Automatic choice, 015 Size estimates. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/texture/artist126`, `src/editor/render_view.cpp`, `tests/artist126/codec`, `stress/artist126/codec`, `tools/artist126/codec_checks`. Use only the relevant subset.

## Acceptance criteria

1. Share settings across export, baking and Live Link. Reuse identical conversions, invalidate changed settings and verify untouched source hashes.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Run tests/artist126/codec/a126_codec_tests.cpp on isolated data. Use a126_codec_convert.h for render output and provide shared call sites to Hub. Test identical copies, pixel and settings changes, stale error prevention, immutable inputs and concurrent reuse. Resizing and preset selection occur upstream. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1171-export-and-reuse.md with the relevant guide changes under ADR 0123.

## Outcome

Windows CPU harness on 727fe12a with image 3840647fc and the requested canvas patch. test_a126_codec_core and test_a126_codec_policy passed 120 reduced and 126 optional PNG/OpenEXR checks. Evidence in build/codec/reduced-join.log and full-join.log. The independent test engineer supplied the initial fixtures. Review identified RGB layout, override propagation and glTF failure handling. The revised candidate has dedicated regression cases. Hub retains shared wiring, execution of the glTF destination, baked compression and shared color/data export tests, joined Windows/Linux editor and receiver matrix.
