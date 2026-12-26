# 1368: Center CPU Path samples for paired reference captures

- **Status:** approved for dispatch
- **Authorization:** Hub assignment under the owner-approved 1.2.5 plan, #555, base 214db0f36
- **Requirements:** R-05, R-10
- **Decisions:** ADR 0216, ADR 0052
- **Implementation:** sampling worker, independent test engineer then reviewer
- **PR:** #555 via Hub

## Goal
Give the paired diagnostic a real center ray and reproducible path seed. At baseline PathTracer::render_cpu always consumes two PCG offsets even at one sample.

## Scope
Only explicit headless native references. The sender owns freezing, clocks and transaction identity. The shared validator owns the 1920 by 1080 requirement, common policy and receiver applicability. No transport, regular UI, scene serialization, GPU or look schema changes.

## Likely files
- src/render/pathtracer.{h,cpp}, CPU sampling helper and src/editor/render_view.cpp (reference sampling only)
- tests/test_render.cpp

## Acceptance criteria
1. With a valid reference ID and BLENDITY_REFERENCE_SAMPLING=center-v1, use one CPU Path sample at (x+0.5,y+0.5) with top-left origin. Seed remaining work with pcg_hash(pixel*9781+sample*6271+1) without consuming jitter draws.
2. Require a full resolution opaque unfiltered pinhole job, Standard EV0, CPU only, one sample, no AA, denoise or guiding. Refuse a centered receipt for unknown modes, mismatches and incomplete renders. No history or dynamic scaling in this final CPU path.
3. Record seed 1, actual sample count, jitter center and algorithm path-center from completed settings. Keep ordinary PCG offsets, draw order and legacy reference output intact.
4. Test real ray placement, repeatability, opt-in isolation and refusal. Defer paired URP verification to the Hub.

## Tests and checks to run
Focused CPU checks, fragment check and diff hygiene here. Hub runs render and editor groups on Windows and Linux, CI, then calibrated patch and frozen Mansion 0 and 66 in one session plus repeats and abort checks.

## Risks and edge cases
A nominal seed on URP, a stale receipt, or a GPU fallback would misrepresent applied sampling. No lock or comparison credit derives from these fields alone.

## Documentation to update
changelog.d/1368-centered-reference.md

## Outcome
- Implemented in PTSettings, PathTracer::render_cpu, Editor::snapshot_reference and Editor::completed_reference. Admission requires CPU Path, 100 percent, no filtering, guiding, transparency, lens blur or denoising, with Standard at effective EV0. The final path resets accumulation in PathTracer::set_camera. Only the diagnostic adds sampling.algorithm.
- Independent tests in tests_reference_1368 exercise hit coverage, saved receipts, repeatability and rejection. Independent review approved and suggested a persistent random-state check. Added half-opacity and opaque controls at pixel 5 to detect two discarded draws.
- Windows Clang C++17 syntax passed for the three changed translation units. The scratch build/1368/check.py harness compiles the ray-generation excerpts with identity inverse view-projection and compares with 214db0f36. It checked 2,073,834 center positions and PCG states and 6,221,502 ordinary samples. Fragment check passed.
- Offline build/1368/reproject.py used the four s1132/v20cd/next/decoded diagnostic matrices, projecting points ten units along centered rays into the archived URP linear camera. Maximum absolute error per axis was 0.005687 pixels rounded up. This checks projection math only. All four old pairs remain blocked.
- Hub still needs joined Windows and Linux render and editor runs, including 1336 and 1368, CI, actual URP raster alignment and the paired captures above. No visual acceptance claimed.
