# 0944: Auto Collider fit diagnostics

- **Status:** in review
- **Authorization:** Owner approved 0932 through 0970 on 2026-12-21, Hub dispatch 0944 and CI follow-up for #551 at f922bc7a and Hub dimensional verification at e38af8a5 and arch follow-up at 80ade49d, including Hub Linux compiler correction and hosted ramp repair at be6a71ef.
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
5. Provide separate conservative upper bounds on missed and excess distance in local metres for 0958. Preserve diagnostic fractions, cubic metres and protection. Test equal padding on different footprints, corner displacement, gaps, cancellation and refusal on exhausted budgets.
6. Certify a concave, constant-depth arch with matching convex trapezoidal prisms. Check the reverse direction for filled openings, missing piers, malformed extrusion and exhaustion. Keep existing convex ramp checks, protection and profile limits.
7. GCC must accept the C++17 strip edge assignment with unchanged endpoint order and geometry.
8. Keep exact ramp incidences coplanar under fused evaluation, including a fourth vertex across the extrusion. Reject real out-of-plane changes without changing distance limits.
9. Existing affected groups and editor remain green on the joined revision.

## Tests and checks to run
- Independent native fixtures for the cases above, plus isolated arithmetic and source checks. Hub runs registered tests and editor on Windows and Linux, geometry stress and full CI.
- Reproduce [CI run 50954866594](https://github.com/EmilianoManaloIV/blendity/actions/runs/50954866594) with a focused parity check. Hub reruns joined tests.
- Use isolated arithmetic and syntax checks only for the dimensional follow-up. Hub owns native verification.

## Risks and edge cases
The joined gate compared fractions and cubic metres to metre limits. Keep the diagnostic grid independent of acceptance. Bound distance over convex regions by their vertices, partition orthogonal regions at boundary planes, and refuse missing proofs. Padding applies once and counts toward the final distance.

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

### Distance bounds
Architecture supplied 0.020 m missed and 0.010 m excess in the padded trace. The 0958 gate must compare those limits to fit_distance_bounds only on Ready. Existing diagnostics and explicit protection remain independent. A 10 mm per-axis expansion reaches 17.32 mm at a box corner. Refusal at the default limit is appropriate.

The proof partitions orthogonal solids along source planes. Convex solids and convex planar sheets use supporting planes and edges. Enclosing boxes for curved and rotated shapes can overestimate the bound. Nonorthogonal concave sources without a proof return Unresolved. Independent fixtures cover missed seams, padding and resource limits. Native acceptance and joined integration remain with Hub.


### Arch follow-up at 80ade49d
The previous 20-box approximation reaches y = 2.15625 m at the 2.2 m crown. Its 43.75 mm intrusion exceeds both limits. The conservative convex check also refused a faithful concave extrusion because it had no partition proof. Verify a two-plane extrusion from its side triangles and split at projected source vertices. Each strip must have one lower and one upper boundary. Bound both directions against individual convex pieces. Refuse uncertain geometry and leave protection to the existing independent checks.

An isolated constant-evaluation check with the reference arch geometry and 26 matching convex prisms bounded both directions below one micrometre. Independent tests add filled, missing and tapered cases. Joined native candidate generation and protection remain with Hub.

### Linux compiler correction
GCC 15.2 reproduced the Linux build failure at metrics.cpp line 365. Constructing a typed Strip::Edge before assignment preserves both endpoint calculations and the selected edge. GCC and Clang C++17 syntax checks passed. The Hub owns the joined rebuild.

### Hosted ramp repair
The hosted executable refused every ramp candidate at distance_bounds. Reproduce the signed residual using its multiply-add order, then check the same ramp with rotated triangle starts and a genuinely displaced fourth corner. Check local initialization, preserve protection and keep both profile limits unchanged.

The hosted multiply-add order produced a false positive side of 2.3874e-16. Recognize exact triangle vertices and axis-parallel translations of the opposite vertex before the sign test. Round remaining products separately. No uninitialized local was found. Isolated Clang probes passed all 36 checks under each of three contraction settings. Joined Linux verification remains with Hub.
