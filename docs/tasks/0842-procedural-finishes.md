# 0842: Editable finishes and close-up live textures

- **Status:** in review
- **Authorization:** Owner request for more presets and less CPU use at close range.
- **Requirements:** R-04, Q-03, Q-04
- **Decisions:** ADR 0188
- **Implementation:** Independent procedural texture worker, with separate review.
- **PR:** pending

## Goal
Offer six editable surface finishes from the Textures picker and reduce CPU time when a live procedural mesh fills the view.

## Scope
Editable presets and exact periodic noise reuse. No changes to filtering or export formats.

## Likely files
Texture recipes and periodic noise in src/texture/{procedural_texture,texture_layers}.cpp, Perlin helper in src/scene/material.{h,cpp}, tests/test_assets.cpp, guide and fragment. No changes to sampling density, filtering, stored files, GPU or other noise consumers.

## Acceptance criteria
1. All six names produce distinct pictures, with editable settings and no unknown fields.
2. Compare coherent and reference fBm over repeated cells, sign changes, lattice boundaries and forced evictions.
3. Compare captured CPU deferred close-up frames against stock with the same settings and exact bytes. Use paired orders with stock drift, include Bricks and Noise and an image control. Keep gains above drift and avoid material regressions.

## Tests and checks to run
Run assets, render and editor groups on Windows/Linux plus texture stress through Hub. Independent review and publication belong to Hub.

## Risks and edge cases
Cold and interleaved lookups, cross-thread state, cache collisions and arithmetic changes. Revert the optimization independently of presets if parity fails.

## Documentation to update
See docs/guides/procedural-finishes.md, ADR 0188 and the 0842 changelog fragment.

## Outcome

Focused Windows verification passed. The two new test bodies and the existing menu registry test ran in a private harness, 22 checks with zero failures. All 42 recipes across seven themes evaluated at 64 px with 35 distinct average colours. The six new albedos were distinct. The picker reads this registry in Editor::draw_texture_preset_items. Interactive menu clicks remain untested.

### CPU close-up comparison

Reproduced stress/stress_main.cpp test_textures in a private driver with the same deferred 1920 by 1080 quad, 60 degree camera at z = -0.4, 256-square colour and normal maps. Used four threads, MSVC 14.51 /O2 /fp:fast without LTCG. Recompiled material, procedural_texture and texture_layers from ce0c72f9 and candidate against the same read-only aa738323 dependency-free Windows bank. No changes to those three production units between the two bases. One warm-up followed by six complete begin/clear/add/flush frames per case per process. Timed with steady_clock and GetProcessTimes. Compare stock/candidate then candidate/stock. Drift is the larger absolute pair difference in four additional stock processes.

| Case | Wall ms stock to candidate, each order | Wall drift ms | Process CPU ms stock to candidate, each order | CPU drift ms |
| --- | --- | --- | --- | --- |
| Bricks image | 147.482 to 148.318, 145.962 to 145.656 | 3.446 | 575.521 to 567.708, 559.896 to 572.917 | 7.812 |
| Bricks live | 354.647 to 326.905, 361.536 to 333.014 | 11.226 | 1401.042 to 1291.667, 1429.688 to 1278.646 | 39.062 |
| Noise live | 495.055 to 384.264, 494.499 to 384.342 | 1.555 | 1942.708 to 1523.438, 1968.750 to 1502.604 | 13.021 |

Both live cases cleared drift in both orders. Image wall time stayed within drift. Image CPU moved in opposite directions with one increase of 13.021 ms above the 7.812 ms drift threshold. The image path bypasses the live sampler. No control gain claimed. The test measures work per rendered frame, not utilization during idle or general editor responsiveness. Bricks remains over twice the image frame cost. No claim for every stack or machine.

An initial version changed six Noise display bytes by one level. Keeping the gradient call boundary on MSVC restored parity. All 24 final frame captures compared exactly to the respective stock RGBA buffers. Scratch evidence in build/0842 includes probe.cpp, timing.py and timing.log. The timing window and compiler slots were released. Hub owns independent review, joined assets/render/editor, textures stress and CI.

Joined review confirmed the thread-local cache key and fallback. Windows reduced and full render groups passed 40,706 and 40,827 checks. The quick procedural texture stress run exercised 343 hostile settings with no problems. Live Shading still missed the two-times-image target under load, so the controlled experiment above is the basis for the narrow claim. Turn Live Shading off to sample the generated image instead.
