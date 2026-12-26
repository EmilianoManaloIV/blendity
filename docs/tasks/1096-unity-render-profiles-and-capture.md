# 1096 Unity render profiles and capture

- **Status** Approved under Hub 1.2.5 dispatch at 439a18a3
- **Requirements** R-05 camera and look, R-06 image export, R-10 filter translation, R-11 preserve lighting, Q-03 through Q-06 tests, on-demand work and reversible changes
- **Decisions** ADR 0183 and 0197, preserve native lighting and reflection data
- **Implementation** Unity receiver worker. PR through Hub only.

## Goal
Inspect the active pipeline, translate supported look controls and export an applied camera frame for calibration.

## Scope
Keep existing camera and light shadow messages. Map world and post effects where available. Leave native profiles intact. No wire changes, bake or automatic parity claim.

## Likely files
Unity LiveLinkLook.cs, BlendityLook.cs, RenderProfiles.cs and companion metadata, tools/ll125/tests/1096.

## Acceptance criteria
1. Built-in works without optional packages. Unknown pipelines clearly skip translation.
2. Generated overrides can be removed without changing native volumes. Restore ambient, reflection and fog. Preserve opted-out settings.
3. Explicit capture exports image and applied camera evidence or reports failure without leaving a changed target. Compare calibrated patches only for matched inputs.

## Tests and checks to run
CPU fixtures for mapping, rejection and recovery. Hub Unity slot for package matrix, reconnect, persistence, GPU readback, timing and 1068 matched comparisons at 1920 by 1080 per checks.md.

## Risks and edge cases
Package API drift, temporal effects, local volume blending, inactive scenes, missing sky textures and unsupported output conversions.

## Documentation to update
1096 changelog fragment and sample.

## Outcome
At base 439a18a3 plus this round, run tools/ll125/tests/1096/check.ps1 with the 2022.3.22f1 and 6000.6.7f1 Editor directories. Both compiled Runtime and Editor sources together with the smoke fixture against managed references without SRP assemblies. The production SavePair method passed write, conflicting sidecar rollback and retry. Unity 6 warned about existing obsolete APIs elsewhere. py tools/unity_meta.py --check passed.

Independent CPU testing found a local profile replacement could be disabled. The restore and pipeline paths now check ownership. Independent review found shared profile destruction, uncleared frame data and drive-relative paths. Cleanup now checks other loaded volumes and export rejects ambiguous paths and backgrounds.

Hub must run Check1096.Run in a disposable project per pipeline, verify package asmdefs without optional dependencies, replay legacy scenes, save/reopen and compare actual calibrated patches through 1068 and 1089. No Unity editor, GPU or CI evidence yet. Camera and shadow controls remain in LiveLinkApplier. Built-in post is metadata only. HDRP gradient and fog, grading and fixed exposure are previews. Unsupported skies and filters require local setup. Capture is a synchronous display export only. The observation JSON is incomplete for matching without external timing and renderer evidence.

## Joined verification

Validate the camera documentation fragment with the repository changelog checker before folding it into README.md. Preserve the camera instructions.
