# 1167: HDR and alpha

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 012 belongs to codec.
- **Requirements:** R-04, R-05, Q-03 through Q-06
- **Decisions:** ADR 0226, ADR 0123.
- **Implementation:** codec worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Check linear EXR with lossless ZIP where supported and preserve floating point bake data. Verify values above one and explain unavailable formats.

## Scope

Plan 012 covers hdr and alpha. Coordinate with 004 Capability exchange, 009 Image inspection. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/texture/artist126`, `src/editor/render_view.cpp`, `tests/artist126/codec`, `stress/artist126/codec`, `tools/artist126/codec_checks`. Use only the relevant subset.

## Acceptance criteria

1. Check linear EXR with lossless ZIP where supported and preserve floating point bake data. Verify values above one and explain unavailable formats.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Run tests/artist126/codec/a126_codec_tests.cpp on isolated data. Exercise a126_codec_convert.h with linear RGBA including negative, >1 and fractional alpha. Verify EXR ZIP FLOAT by reading channels directly on full builds. Reject unavailable build or destination and float to PNG/JPEG. Preserve hidden RGB through PNG. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1167-hdr-and-alpha.md with the relevant guide changes under ADR 0123.

## Outcome

Windows CPU harness on 727fe12a with image 3840647fc and the requested canvas patch. test_a126_codec_core and test_a126_codec_policy passed 120 reduced and 126 optional PNG/OpenEXR checks. Evidence in build/codec/reduced-join.log and full-join.log. The independent test engineer supplied the initial fixtures. Review identified RGB layout, override propagation and glTF failure handling. The revised candidate has dedicated regression cases. Hub retains shared wiring, execution of the glTF destination check, joined Windows/Linux editor and receiver matrix.
