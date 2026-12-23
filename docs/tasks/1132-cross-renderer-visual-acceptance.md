# 1132: Cross-renderer visual acceptance

- **Status:** in review
- **Authorization:** owner-approved 1.2.5 plan, verification round 1132
- **Requirements:** R-05 camera/color, R-06 capture interchange only, R-10 filters, R-11 lighting, Q-03 tests, Q-04/Q-06 offline analysis, Q-05 read-only
- **Decisions:** 1068 LookCapture v1 (proposed ADR 0216), ADR 0123, ADR 0134
- **Implementation:** verification worker on 439a18a3
- **PR:** Hub integration

## Goal
Locate independent exposure, shadow, sky, color and missing-material defects in matched captures across eleven profiles.

## Scope
Offline evidence and named blockers for ten scenes. Hub schedules GPU, engine and joined checks. No editor, peer, project, override or bake changes.

## Likely files
tools/ll125/visual/ and changelog.d/1132-cross-renderer-visual-acceptance.md.

## Acceptance criteria
1. Enumerate all 110 cells including separate VR eyes. Absent, stale, mismatched or corrupt evidence blocks comparison.
2. Read matched linear and display pixels separately. Report landmark displacement, relative luminance and CIEDE2000 against provisional calibrated gates (1 px, 5%, 3 at 1080p). Isolate shadow contrast, sky and material inventory. Deliberate regressions fail corresponding checks.
3. Require human review for artistic and renderer differences. No automatic parity. Record route and limitations.

## Tests and checks to run
Independent CPU fixtures, deliberate defects, missing and restored files, matrix coverage, changelog check. Hub verifies actual captures, repeatability, full tests and stress on joined revision.

## Risks and edge cases
Stereo, temporal effects, color transforms, unsupported routes and absent native material observations can invalidate comparisons.

## Documentation to update
Local capture instructions and round fragment.

## Outcome
CPU fixtures exercise deliberate regressions, metadata, loss and recovery.
Independent review identified mixed stereo runs. Added a cross-eye identity
check and regression. All 110 real cells remain blocked awaiting joined
captures, repeatability and human review. See the Hub return for evidence.

## Joined integration on 48a814e1 (approved)
Collect native Unity, Unreal, Godot and Blender evidence from isolated runs,
pair with actual Blendity frames and observed probe sheets, and automate the
ten-scene report. Bind evidence to gallery inputs, joined revision, stage and
eye. Cross-check j1130 live observations where available. Fail closed on
missing provenance, unsupported exports and stale captures. CPU-test native
formats and intentional failures. Engine work requires a Hub slot. No edits
outside visual tooling and this specification.

Joined CPU outcome: 19 checks passed including native sidecar rejection,
PNG-to-metric and ZIP EXR round trips, and j1130 session binding. Review
caught headless scene selection and Unreal effect mismatches. Both now
have regression coverage. Engine and GPU qualification remains pending.

## Package staging for 0a5b077c5 (approved)
Generate and revalidate isolated camera jobs and observation sheets from
all ten verified gallery pairs. Inventory j1130 all2 and all3 observations
under their actual revisions. Reject mismatched package, gallery, pose
or incomplete job sets. Preserve edit and native setup as pending gates.
CPU only until the Hub allocates the visual slot.
