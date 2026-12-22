# 0944: Auto Collider fit diagnostics

- **Status:** in review
- **Authorization:** Owner approved 0932 through 0970 on 2026-12-21, Hub dispatch 0944 and CI follow-up for #551 at f922bc7a.
- **Requirements:** R-01, Q-01
- **Decisions:** ADR 0196 and shared 0932 contract
- **Implementation:** planning task for geometry
- **PR:** [#551](https://github.com/EmilianoManaloIV/blendity/pull/551)

## Goal
Identify a collider that covers the entire doorway surface while filling the opening.

## Scope
- In scope are independent area-weighted face probes, solid volume sampling, overlap, protected center checks and sampling uncertainty in local metres.
- Mesh certification, continuous clearance, orchestration, UI and registration belong to other tasks.

## Likely files
- src/scene/ac123/metrics.h and metrics.cpp
- tests/ac123/test_metrics.cpp

## Acceptance criteria
1. A spanning box over a doorway reports zero missed surface and positive excess and fails the protected center check. Matching pieces leave the opening clear.
2. Missing pieces increase missed area. Duplicate solids count overlap once per occupied cell. Triggers do not obstruct.
3. Report sampling resolution and never certify continuous clearance. Unknown interiors, malformed data, exhausted work or cancellation cannot report success.
4. Keep exact zero excess and overlap for a matching six-cell doorway, including shared triangle diagonals under different floating-point contraction modes. Retain positive excess and blocked center for the spanning box.
5. Existing affected groups and editor remain green on the joined revision.

## Tests and checks to run
- Independent native fixtures for the cases above, plus isolated arithmetic and source checks. Hub runs registered tests and editor on Windows and Linux, geometry stress and full CI.
- Reproduce [CI run 50954866594](https://github.com/EmilianoManaloIV/blendity/actions/runs/50954866594) with a focused parity check. Hub reruns joined tests.

## Risks and edge cases
Grid centers can miss narrow gaps and small solids. Require certified closed triangulated or planar convex faces for volume parity. Open input has no known excess.

## Documentation to update
- changelog.d/0944-metrics.md

## Outcome
The original implementation added independent probes and five test cases. The CI follow-up adds a sixth. The independent test engineer checked the doorway fixture topology and arithmetic (4 cubic metres excess and 2 cubic metres duplicate overlap). Clang syntax checks used 0932 headers and a single math header mapping for tests. Joined runtime, stress and CI remain with Hub.

### CI follow-up
Both Linux and macOS failed the exact six-cell doorway assertion. An isolated Clang probe with fused
multiply-add reproduced 1/9 cubic metre of false excess on the doorway and on a matching unit cube.
Evaluating shared edges in a consistent direction with a relative roundoff tie rule restored exact zero.
The independent cube regression exercises both triangle orders. Joined checks remain with Hub.
