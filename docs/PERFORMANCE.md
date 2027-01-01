# Performance, limits and efficiencies
[Brick close-up experiment](tasks/0856-material-destinations.md#result-and-decision) records an unsuccessful height sampling change and a separate renderer motion comparison. The shipped rendering path is unchanged.
[Paired Studio comparisons](tasks/0864-studio-pairs.md) preserve work checks and separate baseline variation from candidate deltas.
[Studio CPU baseline](tasks/0866-studio-baseline.md#baseline-and-boundaries) covers first and warm project entry, mesh commands, Draw, UV packing, 1080p close-ups and OBJ decoding on Windows.
[Final stress coverage](tasks/0872-final-stress.md) inventories named sections and retains incomplete evidence and review flags.
The [Auto Colliders session](../stress/ac123/README.md) separates headless frame samples from the 0934 driver measurements.
## UV projection and island costs (round 644)
[UV packing methods](tasks/0838-uv-packing.md#outcome) compares CPU times and tile coverage on two synthetic meshes.
Cylinder and Sphere Projection removed 36,480 allocations on a selection of 36,480 quads. [The UV survey](perf/0626-uv.md) reports traversal, unwrap, packing and editing costs on connected and fragmented meshes.
## Post-1.0.0 full-size Windows survey (round 585)

The Windows libraries build at `4dbfc99` ran on the 32-thread Ryzen 9 5900XT with an RTX 4070 SUPER. In the full operations sweep, listing GPUs on the starter scene took 187.3 ms in the command and 0.8 ms in the next frame. Switching the worldlike scene to a two-by-three layout took 57.5 ms in the next frame. The other 1,054 observations were within 50 ms.

In Shaded view with caching enabled, moving one object per frame among 50,000 cubes had medians of 218.6–241.9 ms and p95s of 242.7–278.2 ms across three 60-frame runs. The median of the run medians was 222.0 ms against a 16.7 ms target. The earlier committed median was 216.7 ms. The report counted 150,000 instance rows written per frame. Opening Textures with 2,000 entries took 244.7–268.9 ms across three runs against a 100 ms first-frame budget. The next frame took 2.2–2.3 ms. On the synthetic rig, dragging an IK target with realtime GI averaged 73.32 ms with Automatic updates and 12.13 ms with Manual updates. With a live path-traced Camera Preview open, a separate synthetic drag averaged 778.28 ms and peaked at 813.8 ms.

Entering Edit Mode on the 500k sphere took 101.4, 111.9 and 113.0 ms against a 100 ms budget. The committed baseline recorded 100.3 ms. In three diagnostic launches, the first frame spent 33.90–34.31 ms building the flat-shaded render mesh and 42.90–49.93 ms preparing and sending it to the card. The command itself took 0.1–0.5 ms and the second frame took 2.6–2.9 ms. Task 0571 owns the follow-up measurements. [Edit Mode follow-up](tasks/0567-performance-sweep.md#task-0571-edit-mode-first-frame)

Across eight interactive workloads over 200 frames each, Blendity averaged 2.72–6.18 ms per card-presented frame. Blender 5.2.2 LTS measured 6.9–25.5 ms in its corresponding workload reports. Client sizes were 2560 × 1369 and 2560 × 1361 respectively. From process start to exit after presentation, three launches averaged 292.6 ms for Blendity and 3,095.6 ms for Blender. Each tool used its own rendering and startup procedures.

Interactive editor fuzz covered 6,000 frames and 10,621 events without a reported stale frame, missed change or crash. The picking and merge reports identify their skipped slow controls. On the RTX 4070 SUPER, standalone OptiX measured 162.5 samples/s and GPU Compute measured 478.4 samples/s, with a reported mean picture difference of 0.00000. With an empty kernel cache, OptiX took 21.7 seconds for first open and upload, including about 21.4 seconds of kernel compilation.

The combined archived world-and-avatar fixture reproduced the realtime GI drag miss. With card presentation, Automatic lighting updates averaged 123.53 ms and fell back to CPU view rendering. Manual averaged 12.00 ms with one GPU-rendered view. The survey excludes seven reported timings for gestures that failed to start. The nested Unity lightmap steps lacked an Editor license or headless entitlement.

The round report includes the absolute historical comparisons, budget verdicts, peer methods and benchmark coverage. [Task 0567](tasks/0567-performance-sweep.md)

## Pass 24: SideRail's look - the baseline (round 484, measured locally)

Round 484 fixes nothing: it names what makes the owner's imported world look wrong and gives the numbers rounds 485 and
486 have to beat (docs/tasks/0460, "Results", has the reproduction, all 57 materials and the reasoning). SideRail is the
owner's package, never committed: everything here ran in scratch copies, with the build with Blender's libraries, F12's
CPU rasterizer at the six stations (`side_bar_high` and `side_tunnel_eye` are the owner's two views), Unity 2022.3.22f1
for Unity's side.

### The materials (rows for round 485)

| state of the materials (Unity's bake under all) | spawn | spawn_back | floor | ahead | side_bar_high | side_tunnel_eye |
|---|---|---|---|---|---|---|
| as imported in a fresh session | 2.42 / 0.866 | 1.39 / 0.758 | 2.15 / 0.828 | 2.16 / 0.925 | 3.75 / 0.898 | 3.67 / 0.902 |
| **without their maps** (the owner's session) | 4.65 / 0.759 | 1.63 / 0.784 | 6.90 / 0.682 | 5.04 / 0.780 | **13.71 / 0.702** | **12.50 / 0.697** |
| the ten materials' values by hand | 2.42 / 0.867 | 1.39 / 0.758 | 2.15 / 0.829 | 2.17 / 0.926 | 3.74 / 0.905 | 3.58 / 0.912 |
| 16-bit PNGs as stored | 2.42 / 0.866 | 1.39 / 0.758 | 2.15 / 0.828 | 2.16 / 0.925 | 3.73 / 0.898 | 3.67 / 0.902 |
| by hand and 16-bit PNGs as stored (round 485's mark) | 2.42 / 0.867 | 1.39 / 0.758 | 2.15 / 0.829 | 2.17 / 0.926 | **3.71 / 0.905** | **3.57 / 0.912** |

MAE / SSIM against Unity's picture. "Without their maps" is what a session shows after importing the package with the
Materials window open (reproduced in 6 of 7 runs; 17 to 37 of the scene's 38 Unity materials). "By hand" sets the ten
materials whose smoothness is dropped (181 renderer slots; Unity's roughness 0.24 to 0.76, Blendity's 0) to Unity's mean
values; "16-bit PNGs as stored" rewrites the 14 PNGs the libraries build reads brighter (one half reads 186 / 255, not
128) as 8-bit - it changes 4.3 % and 1.7 % of the pixels at the owner's two stations. Without reflections the last two
columns lose 0.36 and 0.57 MAE in the best state: the reflections are not the mirror finish.

Costs round 485 has to place off the frame: the 14 mask maps decode (with their mip levels, one thread) in 1,685 ms with
Blender's libraries and 4,077 ms without; `unity materials` takes 61 ms on SideRail's scene and 114 ms with `all`.

### The lights' intensity

A project made by unpacking a `.unitypackage` has no Unity `ProjectSettings`, so Blendity takes the scene's lights in
gamma - Unity's old default - without saying so; SideRail's own Unity project uses linear intensity (as VRChat's world
template sets it). The chains have passed `unity lightsgamma off` since round 459, so their numbers are of the linear
bake; the owner's own Generate Lighting is not.

| Blendity's own bake, materials as imported | spawn | spawn_back | floor | ahead | side_bar_high | side_tunnel_eye |
|---|---|---|---|---|---|---|
| lights linear (the chains; Pass 21's last row) | 3.53 / 0.846 | 1.35 / 0.773 | 3.04 / 0.844 | 2.25 / 0.936 | 6.64 / 0.863 | 5.97 / 0.885 |
| lights in gamma (what a package's import gives) | 3.16 / 0.909 | 1.17 / 0.834 | 4.86 / 0.891 | 3.11 / 0.941 | **17.76 / 0.734** | **16.40 / 0.761** |

In gamma the owner's two stations are 2.9 and 2.6 times as bright in linear light (mean 0.0284 and 0.0282 against 0.0098
and 0.0109); the bake's noise is about the same (below). Whether such a project should take its lights linear changes what every import from a package looks
like, so it is the owner's decision, not round 485's.

### The bake's noise (rows for round 486)

SideRail at its LightingSettings asset (40 texels a unit, 32 direct and 1024 indirect samples, 2 bounces; 2 pages, 820,031
texels, 890 M rays, every texel gathered on the card), lights linear, seeds 0 and 1 of each. Grain and blotch are round
463's; **specks** are new (`unity_compare.py`, `speck_count`): connected spots of six pixels or more where the two
seeds' pictures of a station differ by more than half the picture's mean light - what a rare bright sample leaves after
the filter, and what the eye calls splotches there. Pass 21's last row was grain 0.382, blotch 0.251, 39 s.

| bake (lights linear unless said) | grain | blotch | blotch, page 0 / 1 | side_bar_high: grain / blotch / specks | side_tunnel_eye: grain / blotch / specks |
|---|---|---|---|---|---|
| today (`pick` 8; 1024 Sobol samples; round 466's filter) | 0.382 | 0.251 | 0.197 / 0.548 | 0.0976 / 0.0318 / **147** | 0.0913 / 0.0279 / **133** |
| every light (`lighting pick off`) | 0.384 | 0.251 | 0.197 / 0.548 | 0.1037 / 0.0283 / 178 | 0.0934 / 0.0257 / 139 |
| `lighting pick 16` | 0.383 | 0.251 | 0.197 / 0.548 | 0.0987 / 0.0268 / 161 | 0.0902 / 0.0243 / 135 |
| `lighting pick 32` | 0.383 | 0.251 | 0.197 / 0.548 | 0.1019 / 0.0279 / 167 | 0.0921 / 0.0251 / 136 |
| the filter off | 5.824 | 1.149 | 1.020 / 1.951 | 1.4997 / 0.4253 / 893 | 1.2847 / 0.4163 / 721 |
| round 423's A-Trous | 0.513 | 0.273 | 0.218 / 0.583 | 0.2445 / 0.0774 / 747 | 0.1925 / 0.0653 / 489 |
| the Baked lights' direct light alone | 0.190 | 0.058 | 0.057 / 0.029 | 0.0315 / 0.0197 / 24 | 0.0398 / 0.0160 / 47 |
| the direct light alone, every light kept | 0.187 | 0.055 | 0.054 / 0.000 | 0.0069 / 0.0019 / 1 | 0.0283 / 0.0030 / 30 |
| no bounce (the lights and the emitters at the texel) | 0.217 | 0.070 | 0.057 / 0.170 | 0.0314 / 0.0197 / 24 | 0.0395 / 0.0160 / 45 |
| no texel filled from its neighbours | 0.373 | 0.253 | 0.200 / 0.527 | 0.0974 / 0.0309 / 147 | 0.0915 / 0.0273 / 137 |
| 256 indirect samples | 1.971 | 0.818 | 0.818 / 0.593 | 0.1073 / 0.0277 / 59 | 0.0912 / 0.0203 / 78 |
| 2048 indirect samples | 0.621 | 0.349 | 0.299 / 0.647 | 0.3174 / 0.0713 / **271** | 0.2878 / 0.0800 / **210** |
| plain random samples | 3.367 | 0.982 | 0.087 / 3.165 | 0.3891 / 0.0951 / 59 | 0.2129 / 0.0386 / 64 |
| lights in gamma | 0.482 | 0.222 | 0.179 / 0.603 | 0.0733 / 0.0229 / 138 | 0.0668 / 0.0193 / 137 |
| the owner's session: no maps, lights in gamma | 2.493 | 1.335 | 0.490 / 4.802 | 0.2081 / 0.0808 / **326** | 0.2729 / 0.0928 / **344** |

The lights kept by chance are not SideRail's noise: a texel keeps 0.17 of them by chance and drops 0.46, with every
light kept the bake's numbers do not move, and in the direct light alone they account for about 20 specks a view. The
filter makes none of it: it takes the specks from about 800 a view to about 140. About 100 of the 140 are in the
gathered bounce, and they grow with the sample count (59 and 78 at 256 samples, 271 and 210 at 2048) - the lead for
round 486: the bake scales the variance it measures for Sobol samples by `4 / sqrt(samples)` (an eighth at 1024), and
its firefly clamp and its filter then take a texel's few rare bright samples for steady light. Round 486's marks: 147
and 133 specks, grain 0.382, blotch 0.251, at no more than 1.25 times the bake time below.

Bake times on a quiet machine (five bakes one after another in one session; the round's final build): the default bake
**38.9 s** (lightmaps 36.5 s, the filter 2.0 s; Pass 21: 39 s), `lighting pick 32` 40.1 s (37.6 s); a session's first
bake 78.3 s (the meshes onto the card and the materials frozen, once). `pick off` and 16 were disturbed by another
worker's build (61.7 and 67.7 s: not timings); by the rays they add - at most 12 M on 890 M - they cost about 1 %.

### `lightmap_quality`: a hall lit by 72 lamps

`lmq::lamp_hall()` is the stand-in for a world whose lamps overlap: 72 Baked point and spot lights in a hall with a side
room, Unity's falloff, 27,693 texels; its reference keeps every light at every texel. Quality against that reference
(the times of this run are not given: it shared the machine with the measurements above):

| scene | texels | relative RMSE | bias | grain | blotch |
|---|---|---|---|---|---|
| a room lit by a ceiling area light | 38,895 | 0.013 | 0.0007 | 0.0084 | 0.0028 |
| a corridor lit by 8 point lights | 31,329 | 0.004 | -0.0003 | 0.0033 | 0.0008 |
| a bent tunnel lit by lamps | 85,896 | 0.103 | -0.0001 | 0.0622 | 0.0209 |
| a courtyard under a sun and the sky | 22,000 | 0.007 | -0.0001 | 0.0055 | 0.0014 |
| a hall lit by 72 lamps (new) | 27,693 | 0.043 | 0.0005 | 0.0327 | 0.0096 |

| `lamp_hall`: lights a texel keeps by chance | filter | relative RMSE | grain | blotch | kept a texel | dropped a texel |
|---|---|---|---|---|---|---|
| every light (`lighting pick off`) | on | 0.010 | 0.0082 | 0.0020 | 0 | 0 |
| about 8 (the bake's own) | on | 0.043 | 0.0327 | 0.0096 | 1.504 | 5.304 |
| about 16 | on | 0.023 | 0.0175 | 0.0054 | 1.321 | 4.332 |
| about 32 | on | 0.015 | 0.0117 | 0.0036 | 1.172 | 3.467 |
| every light | off | 0.013 | 0.0139 | 0.0022 | 0 | 0 |
| about 8 | off | 0.081 | 0.0870 | 0.0132 | 1.504 | 5.304 |

In the hall the picking is the noise - 4.8 times the blotch of keeping every light - where a texel drops 5.3 lights by
chance; on SideRail a texel drops 0.46 and the picking is not. The four older rows are Pass 21's to the last digit.

### The specks (round 486)

SideRail in the scratch copy with round 485's materials, lights linear, 1024 indirect samples, seeds 0 and 1, the build
with Blender's libraries, the card's gather; specks at `side_bar_high` / `side_tunnel_eye` (docs/tasks/0462 has the
candidates and the reasoning):

| bake | grain | blotch | specks | a bake |
|---|---|---|---|---|
| round 484 (materials as mirrors) | 0.382 | 0.251 | 147 / 133 | 38.9 s |
| round 485 (`lighting variancescale on`) | 0.1900 | 0.0550 | 90 / 71 | 38.9 s |
| the noise unscaled everywhere (`off`) | 0.1812 | 0.0532 | 11 / 39 | |
| **round 486: by the samples that carry the light** | 0.1814 | 0.0532 | **11 / 39** | 38.8 s |
| a step at 16 such samples (`step`) | 0.1816 | 0.0533 | 12 / 39 | |
| 2048 samples, round 485 | 0.1644 | 0.0485 | 68 / 66 | |
| 2048 samples, round 486 | 0.1456 | 0.0470 | 13 / 47 | 104.6 s |

The bake times are pairs from one queue with another session's build running, so like for like and not timings; the
change is arithmetic on three numbers a texel in the filter (2.0 s of the bake).

`lightmap_quality`, relative RMSE against the reference (bias unchanged to 0.0001 in every row):

| scene, samples | round 465's scale everywhere | none (`off`) | by the samples that carry the light | a step at 16 |
|---|---|---|---|---|
| room, 256 | 0.0133 | 0.0135 | 0.0133 | 0.0133 |
| room, 1024 | 0.0119 | 0.0116 | 0.0119 | 0.0119 |
| corridor, 256 | 0.0039 | 0.0037 | 0.0039 | 0.0039 |
| tunnel, 256 | 0.1033 | 0.1107 | 0.1061 | 0.1013 |
| tunnel, 1024 | 0.0581 | 0.0621 | 0.0569 | 0.0581 |
| courtyard, 256 | 0.0071 | 0.0083 | 0.0071 | 0.0071 |
| hall, 256 | 0.0433 | 0.0434 | 0.0433 | 0.0433 |

Unscaled everywhere takes the same specks and costs the tunnel 7 %: in dim places the filter then smooths real detail.
The rule built keeps the scale where a texel's samples share its light. What remains on SideRail (11 / 39) is about
the direct light's own (round 484: 24 / 47 with the picking, 1 / 30 with every light kept).

### Pass 24 in one table (round 488)

The owner's report was two things: "a mirror finish" and "splotches still". Both are measured at the two views the
report came from, `side_bar_high` and `side_tunnel_eye`, in a scratch copy of the world. A station's pair is the mean
absolute difference from Unity's own picture (0 to 255, lower is closer) and SSIM (1 is the same picture).

| | before the pass | now | built in |
|---|---|---|---|
| **The mirror finish**: the two views with Unity's bake, in the owner's session (the maps lost: 6 of 7 runs) | 13.71 / 0.702 and 12.50 / 0.697 | 3.71 / 0.905 and 3.57 / 0.912: the maps can no longer be lost | 485 |
| The same, a fresh import that kept its maps | 3.75 / 0.898 and 3.67 / 0.902 | 3.71 / 0.905 and 3.57 / 0.912 | 485 |
| The same views with Blendity's own bake, the lights linear | 6.64 / 0.863 and 5.97 / 0.885 | 6.80 / 0.879 and 6.15 / 0.899 | 485, 486 |
| The same, the lights in gamma (what a project made from the package alone has) | 17.76 / 0.734 and 16.40 / 0.761 | the default is as it was (the owner's decision); not measured again after round 485 | - |
| **The splotches**: specks at the two views, two seeds' bakes compared (the maps present, lights linear; the owner's session counted 326 and 344) | 147 and 133 | 11 and 39 (90 and 71 after 485) | 485, 486 |
| The bake's grain / blotch | 0.382 / 0.251 | 0.181 / 0.053 | 485, 486 |
| More samples (2048) | far more specks than at 1024: 271 and 210 | 13 and 47: far fewer than before, still a few more than at 1024 (11 and 39) - the mark missed by one speck at `side_tunnel_eye` | 485, 486 |
| The default bake of the world | 38.9 s (round 484, a quiet machine) | 38.8 s against 38.9 s for the old reading: a like-for-like pair from one busy queue, not a timing | 486 |
| The same bake's lightmaps (round 487: a quiet machine, three runs) | 37.7 / 39.1 / 36.6 s on one card - a card was sent 8192 texels at a time and mostly waited | 17.7 / 17.5 / 17.8 s on one card, 16.2 / 16.2 / 16.5 s on the owner's two (batches by the cards' speed); the same lightmap on one card and on two | 487 |

What each round did:

| round | task | what |
|---|---|---|
| 484 | 0460 | Nothing fixed: the report reproduced and its causes measured. The mirror finish was materials read before their package's table of ids existed (Metallic 1, Roughness 0, no maps), smoothness dropped on ten worn materials and 16-bit PNGs read as linear. The splotches are specks, counted by `speck_count`; the lights kept by chance are about one speck in seven. |
| 485 | 0461 | Unity materials keep their maps and their gloss: read again where a package's import ends, Reimport Unity Materials for projects already imported, smoothness from the map Unity names, 16-bit PNGs in sRGB (ADR 0131). |
| 486 | 0462 | The bake's filter reads a texel's noise by how many samples carry its light (ADR 0122 amended); `lighting variancescale`. |
| 487 | 0463 | Light cookies were chosen first (the world has none), then two faults of the owner's bake (dropped after the diagnosis), then what was built: Generate Lighting's gather on every ticked graphics card, in batches of what the cards return in about three quarters of a second. The Light Volume mist and OIDN's lightmap weights still wait for the owner to ask. |
| 488 | 0464 | This table. |

Missed or not done, plainly:
- With Blendity's own bake the two views are closer in structure than before (SSIM 0.863 to 0.879, 0.885 to 0.899) but
  not in mean difference (6.64 to 6.80, 5.97 to 6.15), and both still miss the stations' target that Unity's bake now
  passes. What separates the two bakes there was not this pass's question.
- At 2048 samples one view counts 47 specks against a mark of 46.8 (1.2 times the 39 at 1024).
- With Blendity's default bake the dark station `spawn_back` reads SSIM 0.798 against 0.804 before round 486 (mark:
  within 0.005).
- The plan's "blotch under 0.15" is met (0.053), by round 485's materials more than by the bake: round 484 found that
  the blotch is a mean a hundred small spots hardly move, so round 486 was re-cut to count specks instead.
- The 11 and 39 specks left are about what the direct light alone gave in round 484 (24 and 47).
- A saved bake is not marked out of date by round 486: Generate Lighting again to get it.

Open items, ranked:
1. **The lights a texel keeps by chance, spread evenly** (stratified picking): what the remaining specks are. Its mark
   is `lightmap_quality`'s `lamp_hall` (blotch 0.0096 picking 8 against 0.0020 with every light kept).
2. **The Lights Gamma default for a project made from a package**: the largest difference measured on this world (17.76
   at the bar in round 484, before round 485's materials and not measured again, against 6.80 linear now). The
   owner's decision.
3. **Blendity's bake against Unity's at the two views** (6.80 against 3.71): not attributed.
4. On the CPU path the new reading leans towards the old one where the sky lights a texel (never past it).
5. OIDN's lightmap weights would replace the filter round 486 changed: the specks must be counted again with them.
6. A console command on an editor that has no scene reads through a null scene (`Editor::sketch_doc`). Only a test
   can do it today; the sanitizers' job found it in two of round 486's tests.
7. Reimport Unity Materials replaces a value typed on a Unity material; light cookies; the Light Volume mist.

Wall time (local clock, one worker; 2026-11-10):

| round | from - to | hours | of which waiting |
|---|---|---|---|
| 484 | 00:40 - 05:53 | 5.2 | 0.8: a bake that fell back to the CPU |
| 485 | 05:58 - 09:12 | 3.2 | 2.4: held for another pass's timed runs |
| 486 | 09:12 - 11:38 | 2.4 | 0.1 |
| 486's follow-ups | 13:24 - 15:40 | - | the sanitizers' fix after a 1.8-hour hold, then a merge of `main` |

From the session's own log, not from a file in the tree. Waiting was 3.3 of the 10.8 hours, 2.4 of them held for
another pass's timed runs on the one machine; the follow-ups' 1.8-hour hold is beside that total.

## Pass 23: the Blockout kernel (round 476)

Round 476 builds Blockout's kernel - `blockout::build`, pieces in and one closed mesh out (ADR 0128) - and measures it
before anything in the editor is built on it. Two questions decide how the rest of the pass is built: can the mesh of
100 pieces be made again fast enough to drag one of them (the goal: the new mesh within 100 ms), and can a build
without Blender's libraries, which has no boolean at all, make flat walls and square corners.

This machine (AMD Ryzen 9 5900XT, 16 cores / 32 threads, 32 GB, Windows 11), release builds, `blendity_stress --only
blockout`, 2026-11-10 10:22-10:25 with nothing else building or running (the other passes' workers held; a watcher
that read the process list every 10 s saw no other tree's process). The kernel is timed as the editor will call it:
on a thread of its own inside `JobSystem::run_background`, its loops spread over the pool.

The scenes are made by the section, the same every run:
- `interior N`: rooms on a square grid - an Add box of 4.2 x 3.2 x 4.2 m with a Subtract box of 3.8 x 2.8 x 3.8 m
  inside (walls, floor and ceiling 0.2 m), 4 m apart so neighbours share their walls, and door cuts 0.9 m wide and
  2.1 m high through shared walls, down to the floor. 2 x 2 rooms and 2 doors (10 pieces), 6 x 6 and 28 doors (100),
  12 x 12 and 112 doors (400). **One cluster:** every build is the whole interior, also after one door moved.
- `scatter N`: boxes, cylinders and spheres of 0.8 to 1.6 m in turn, every fourth a Subtract, at odd angles, in piles
  of four that don't touch: N / 4 clusters.
- `heap 100`: 100 such pieces through one spot, one cluster.

The columns: `ms / build` the whole Blockout from nothing (the median of 5); `moved` a build after one piece moved -
a door slid 0.3 m along its wall, one piece of one pile - with the cache warm; `until drawn` that plus the result's
first render mesh, the number the 100 ms line is drawn against (the verdict, on the 100-piece rows); the three stage
columns are summed over clusters that are built side by side, so on `scatter` they exceed the time that passed;
`flatness` the farthest any corner of a flat face lies from the side of the piece it names; `corner error` the
farthest a corner of the crisp result lies from the nearest corner of the field result (the measure stops at 0.5 m);
`unresolved` the places whose corner could not be put where its planes meet - their faces stay small.

**With Blender's libraries** (the crisp path is Manifold 3.5.2; the field path is ours):

| first build in the process | ms | then (median of 3) |
|---|---|---|
| interior 100, crisp | 15.47 | 11.19 |
| interior 100, field cell 0.1 | 46.51 | 40.96 |

| row | ms / build | moved ms | render mesh ms | until drawn ms | solids ms | boolean or grid ms | faces ms | clusters | faces | triangles | points | cells | volume error % | flatness m | corner error m | unresolved | verdict |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| interior 10, crisp | 1.65 | 1.48 | 0.81 | 2.29 | 0.02 | 1.36 | 0.23 | 1 | 34 | 100 | 56 | 0 | 0.0000 | 0 | - | 0 | - |
| interior 10, field cell 0.2 | 2.81 | 2.71 | 0.02 | 2.73 | 0.02 | 1.56 | 1.06 | 1 | 34 | 100 | 56 | 13.0k | 0.0000 | 0 | 0 | 0 | - |
| interior 10, field cell 0.1 | 6.80 | 6.78 | 0.03 | 6.81 | 0.02 | 3.72 | 3.15 | 1 | 34 | 100 | 56 | 52.0k | 0.0000 | 0 | 0 | 0 | - |
| interior 10, field cell 0.05 | 21.64 | 21.27 | 0.02 | 21.30 | 0.02 | 11.59 | 10.00 | 1 | 34 | 100 | 56 | 208.0k | 0.0000 | 0 | 0 | 0 | - |
| interior 100, crisp | 11.08 | 11.15 | 0.15 | 11.30 | 0.14 | 9.29 | 1.39 | 1 | 392 | 1004 | 520 | 0 | 0.0001 | 0 | - | 0 | ok |
| interior 100, field cell 0.2 | 13.63 | 13.21 | 0.15 | 13.36 | 0.14 | 6.10 | 6.97 | 1 | 392 | 1004 | 520 | 99.7k | 0.0001 | 0 | 0 | 0 | ok |
| interior 100, field cell 0.1 | 41.19 | 40.68 | 0.14 | 40.83 | 0.17 | 19.57 | 20.47 | 1 | 392 | 1004 | 520 | 398.1k | 0.0001 | 0 | 0 | 0 | ok |
| interior 100, field cell 0.05 | 179.38 | 180.40 | 0.14 | 180.54 | 0.16 | 101.17 | 88.42 | 1 | 392 | 1004 | 520 | 1.59M | 0.0001 | 0 | 0 | 0 | OVER |
| interior 400, crisp | 37.57 | 38.18 | 0.87 | 39.05 | 0.48 | 32.59 | 4.52 | 1 | 1424 | 3980 | 2056 | 0 | 0.0001 | 0 | - | 0 | - |
| interior 400, field cell 0.2 | 45.44 | 45.81 | 0.58 | 46.39 | 0.43 | 18.69 | 25.49 | 1 | 1424 | 3980 | 2056 | 382.3k | 0.0001 | 0 | 0 | 0 | - |
| interior 400, field cell 0.1 | 175.82 | 181.83 | 0.58 | 182.41 | 0.44 | 91.63 | 84.79 | 1 | 1424 | 3980 | 2056 | 1.53M | 0.0001 | 0 | 0 | 0 | - |
| interior 400, field cell 0.05 | 709.85 | 705.93 | 0.50 | 706.43 | 0.41 | 387.34 | 314.59 | 1 | 1424 | 3980 | 2056 | 6.10M | 0.0001 | 0 | 0 | 0 | - |
| scatter 10, crisp | 6.17 | 5.73 | 0.18 | 5.91 | 0.08 | 10.37 | 3.48 | 3 | 738 | 1542 | 764 | 0 | - | 3.6e-07 | - | 0 | - |
| scatter 10, field cell 0.2 | 3.14 | 2.78 | 0.16 | 2.95 | 0.08 | 4.61 | 2.42 | 3 | 661 | 1422 | 731 | 1.3k | 1.0035 | 3.9e-07 | 3.9e-01 | 273 | - |
| scatter 10, field cell 0.1 | 6.30 | 5.93 | 0.37 | 6.30 | 0.09 | 8.05 | 7.19 | 3 | 1513 | 3052 | 1637 | 5.3k | 0.2531 | 3.7e-07 | 2.1e-01 | 304 | - |
| scatter 10, field cell 0.05 | 12.73 | 7.82 | 0.94 | 8.76 | 0.07 | 9.90 | 25.40 | 3 | 2464 | 6432 | 2738 | 22.1k | 0.0284 | 4.0e-07 | 7.7e-02 | 252 | - |
| scatter 100, crisp | 13.58 | 6.52 | 1.36 | 7.88 | 0.74 | 192.65 | 42.78 | 25 | 7493 | 16434 | 8246 | 0 | - | 2.0e-06 | - | 1 | ok |
| scatter 100, field cell 0.2 | 6.82 | 3.39 | 1.46 | 4.85 | 0.74 | 61.73 | 23.91 | 25 | 7197 | 15644 | 7890 | 11.6k | 1.9747 | 1.8e-06 | 5.0e-01 | 3015 | ok |
| scatter 100, field cell 0.1 | 16.52 | 6.72 | 2.19 | 8.91 | 0.82 | 166.51 | 107.74 | 25 | 14446 | 31892 | 16099 | 48.6k | 0.2223 | 2.0e-06 | 5.0e-01 | 3057 | ok |
| scatter 100, field cell 0.05 | 43.71 | 8.63 | 3.01 | 11.64 | 0.74 | 536.32 | 263.43 | 25 | 23228 | 52418 | 25775 | 199.8k | 0.0200 | 2.0e-06 | 2.7e-01 | 2370 | ok |
| scatter 400, crisp | 49.24 | 8.44 | 3.20 | 11.64 | 2.81 | 945.46 | 182.91 | 100 | 29948 | 65402 | 32836 | 0 | - | 3.8e-06 | - | 1 | - |
| scatter 400, field cell 0.2 | 21.48 | 5.51 | 3.36 | 8.87 | 2.87 | 336.11 | 102.93 | 100 | 29564 | 63882 | 32141 | 46.9k | 2.1243 | 3.8e-06 | 5.0e-01 | 12825 | - |
| scatter 400, field cell 0.1 | 60.48 | 8.93 | 6.16 | 15.09 | 2.63 | 849.21 | 491.54 | 100 | 59600 | 132124 | 66315 | 198.5k | 0.2359 | 3.8e-06 | 5.0e-01 | 12578 | - |
| scatter 400, field cell 0.05 | 161.77 | 11.75 | 9.01 | 20.76 | 2.70 | 2816.76 | 1227.57 | 100 | 85963 | 193436 | 96388 | 816.0k | 0.0182 | 3.8e-06 | 5.0e-01 | 9405 | - |
| heap 100, crisp | 131.25 | 131.73 | 0.51 | 132.24 | 0.67 | 120.21 | 5.36 | 1 | 1463 | 3668 | 1822 | 0 | - | 1.5e-07 | - | 0 | - |
| heap 100, field cell 0.2 | 42.28 | 42.40 | 0.27 | 42.66 | 0.72 | 33.70 | 2.57 | 1 | 1199 | 2588 | 1272 | 1.4k | 3.9748 | 1.2e-07 | 5.0e-01 | 489 | - |
| heap 100, field cell 0.1 | 46.80 | 46.66 | 0.91 | 47.57 | 0.62 | 25.50 | 15.28 | 1 | 3082 | 6922 | 3452 | 6.0k | 0.5904 | 1.5e-07 | 2.0e-01 | 643 | - |
| heap 100, field cell 0.05 | 89.86 | 92.25 | 1.43 | 93.68 | 0.80 | 22.67 | 61.74 | 1 | 6942 | 16544 | 7630 | 25.8k | 0.1080 | 1.5e-07 | 1.4e-01 | 643 | - |

| called from the main thread | ms / build |
|---|---|
| interior 100, crisp | 12.33 |
| interior 100, field cell 0.1 | 40.23 |

| blended: scatter 100, a Blend radius of 0.25 m on every fifth piece | ms / build | clusters | faces | of them blended | triangles | points | result |
|---|---|---|---|---|---|---|---|
| cell 0.2 | 17.53 | 25 | 8565 | 5297 | 17992 | 9048 | closed |
| cell 0.1 | 34.88 | 25 | 25314 | 18838 | 52286 | 26195 | closed |
| cell 0.05 | 114.83 | 25 | 87014 | 68529 | 177062 | 88579 | closed |

| sweep | arrangements | built | pieces skipped | refused | problems | with small faces on top of others | with faces of no area | unresolved places |
|---|---|---|---|---|---|---|---|---|
| crisp, boxes on a 0.25 m grid | 2000 | 2000 | 0 | 0 | 0 | 0 | 2 | 3 |
| crisp, the same boxes turned as a whole | 2000 | 2000 | 0 | 0 | 0 | 0 | 6 | 6 |
| crisp, any pieces | 2000 | 2000 | 936 | 0 | 0 | 1 | 45 | 113 |
| field cell 0.08, boxes on a 0.25 m grid | 2000 | 2000 | 0 | 0 | 0 | 2 | 1 | 80 |
| field cell 0.08, the same boxes turned as a whole | 2000 | 2000 | 0 | 0 | 0 | 42 | 12 | 14895 |
| field cell 0.08, any pieces | 2000 | 2000 | 936 | 0 | 0 | 185 | 56 | 56945 |

**Dependency-free build** (no Manifold: every cluster by the field path; this is the build CI tests). The same code
runs 4 to 23 % slower on the interiors here than in the libraries build, whose allocator is oneTBB's (ADR 0112) -
the likely reason, not measured:

| first build in the process | ms | then (median of 3) |
|---|---|---|
| interior 100, field cell 0.1 | 48.27 | 50.18 |

| row | ms / build | moved ms | render mesh ms | until drawn ms | solids ms | boolean or grid ms | faces ms | clusters | faces | triangles | points | cells | volume error % | flatness m | corner error m | unresolved | verdict |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| interior 10, field cell 0.2 | 2.99 | 3.12 | 0.87 | 3.99 | 0.02 | 1.69 | 1.21 | 1 | 34 | 100 | 56 | 13.0k | 0.0000 | 0 | - | 0 | - |
| interior 10, field cell 0.1 | 7.89 | 7.74 | 0.03 | 7.78 | 0.02 | 4.17 | 3.46 | 1 | 34 | 100 | 56 | 52.0k | 0.0000 | 0 | - | 0 | - |
| interior 10, field cell 0.05 | 26.52 | 25.95 | 0.03 | 25.99 | 0.02 | 14.02 | 11.61 | 1 | 34 | 100 | 56 | 208.0k | 0.0000 | 0 | - | 0 | - |
| interior 100, field cell 0.2 | 15.83 | 15.94 | 0.19 | 16.13 | 0.22 | 6.96 | 8.40 | 1 | 392 | 1004 | 520 | 99.7k | 0.0001 | 0 | - | 0 | ok |
| interior 100, field cell 0.1 | 48.51 | 48.46 | 0.18 | 48.64 | 0.22 | 23.29 | 23.37 | 1 | 392 | 1004 | 520 | 398.1k | 0.0001 | 0 | - | 0 | ok |
| interior 100, field cell 0.05 | 188.87 | 189.28 | 0.17 | 189.46 | 0.21 | 131.09 | 90.07 | 1 | 392 | 1004 | 520 | 1.59M | 0.0001 | 0 | - | 0 | OVER |
| interior 400, field cell 0.2 | 54.23 | 54.01 | 0.62 | 54.62 | 0.67 | 22.26 | 28.87 | 1 | 1424 | 3980 | 2056 | 382.3k | 0.0001 | 0 | - | 0 | - |
| interior 400, field cell 0.1 | 183.94 | 183.97 | 0.67 | 184.64 | 0.78 | 88.96 | 91.17 | 1 | 1424 | 3980 | 2056 | 1.53M | 0.0001 | 0 | - | 0 | - |
| interior 400, field cell 0.05 | 741.23 | 737.94 | 0.57 | 738.50 | 0.66 | 413.30 | 325.54 | 1 | 1424 | 3980 | 2056 | 6.10M | 0.0001 | 0 | - | 0 | - |
| scatter 10, field cell 0.2 | 2.73 | 2.34 | 0.18 | 2.52 | 0.07 | 3.72 | 1.99 | 3 | 661 | 1422 | 731 | 1.3k | - | 3.9e-07 | - | 273 | - |
| scatter 10, field cell 0.1 | 7.12 | 5.76 | 0.49 | 6.25 | 0.09 | 9.61 | 6.73 | 3 | 1513 | 3052 | 1637 | 5.3k | - | 3.7e-07 | - | 304 | - |
| scatter 10, field cell 0.05 | 21.65 | 8.12 | 0.93 | 9.05 | 0.10 | 29.06 | 21.91 | 3 | 2464 | 6432 | 2738 | 22.1k | - | 4.0e-07 | - | 252 | - |
| scatter 100, field cell 0.2 | 7.80 | 3.11 | 1.71 | 4.82 | 1.01 | 75.61 | 24.44 | 25 | 7197 | 15644 | 7890 | 11.6k | - | 1.8e-06 | - | 3015 | ok |
| scatter 100, field cell 0.1 | 19.79 | 6.59 | 2.22 | 8.81 | 0.93 | 190.01 | 111.34 | 25 | 14446 | 31892 | 16099 | 48.6k | - | 2.0e-06 | - | 3057 | ok |
| scatter 100, field cell 0.05 | 50.25 | 8.92 | 2.96 | 11.88 | 0.78 | 608.50 | 286.49 | 25 | 23228 | 52418 | 25775 | 199.8k | - | 2.0e-06 | - | 2370 | ok |
| scatter 400, field cell 0.2 | 23.67 | 5.35 | 3.65 | 8.99 | 2.84 | 335.29 | 126.36 | 100 | 29564 | 63882 | 32141 | 46.9k | - | 3.8e-06 | - | 12825 | - |
| scatter 400, field cell 0.1 | 61.57 | 8.84 | 6.76 | 15.60 | 2.77 | 873.87 | 600.28 | 100 | 59600 | 132124 | 66315 | 198.5k | - | 3.8e-06 | - | 12578 | - |
| scatter 400, field cell 0.05 | 168.78 | 11.57 | 9.88 | 21.45 | 3.07 | 2812.32 | 1396.16 | 100 | 85963 | 193436 | 96388 | 816.0k | - | 3.8e-06 | - | 9405 | - |
| heap 100, field cell 0.2 | 43.77 | 43.08 | 0.36 | 43.44 | 0.79 | 34.65 | 2.50 | 1 | 1199 | 2588 | 1272 | 1.4k | - | 1.2e-07 | - | 489 | - |
| heap 100, field cell 0.1 | 48.60 | 51.22 | 1.16 | 52.38 | 0.87 | 25.22 | 16.71 | 1 | 3082 | 6922 | 3452 | 6.0k | - | 1.5e-07 | - | 643 | - |
| heap 100, field cell 0.05 | 97.51 | 98.42 | 1.63 | 100.04 | 0.82 | 23.50 | 66.51 | 1 | 6942 | 16544 | 7630 | 25.8k | - | 1.5e-07 | - | 643 | - |

| called from the main thread | ms / build |
|---|---|
| interior 100, field cell 0.1 | 46.71 |

| blended: scatter 100, a Blend radius of 0.25 m on every fifth piece | ms / build | clusters | faces | of them blended | triangles | points | result |
|---|---|---|---|---|---|---|---|
| cell 0.2 | 15.93 | 25 | 8623 | 5297 | 18056 | 9080 | closed |
| cell 0.1 | 46.14 | 25 | 26368 | 18838 | 54724 | 27410 | closed |
| cell 0.05 | 150.06 | 25 | 91584 | 68529 | 186754 | 93427 | closed |

| sweep | arrangements | built | pieces skipped | refused | problems | with small faces on top of others | with faces of no area | unresolved places |
|---|---|---|---|---|---|---|---|---|
| field cell 0.08, boxes on a 0.25 m grid | 2000 | 2000 | 0 | 0 | 0 | 2 | 1 | 80 |
| field cell 0.08, the same boxes turned as a whole | 2000 | 2000 | 0 | 0 | 0 | 42 | 12 | 14895 |
| field cell 0.08, any pieces | 2000 | 2000 | 936 | 0 | 0 | 185 | 56 | 56945 |

**What the numbers say**
- **Dragging a piece in a 100-piece interior fits the budget on both paths.** From a door moving until the new mesh
  can be drawn: 11.3 ms by Manifold; 40.8 ms by the grid at a cell of 0.1 m, half the wall (48.6 ms in the
  dependency-free build); 13.4 / 16.1 ms at 0.2 m. The line is 100 ms. At 0.05 m the grid is over it (181 / 189 ms):
  its cost is the surface over the cell squared, four times for half the cell (13.6 -> 41.2 -> 179 ms a build).
- **400 pieces:** 39 ms by Manifold. The grid stays under 100 ms at 0.2 m (46 / 55 ms) and takes 182 / 185 ms at
  0.1 m: an interior of that size wants the libraries, or a coarser cell while a piece is dragged and the fine one
  when it is let go.
- **Where the cell resolves the pieces the two paths give the same mesh.** `interior 100` is 392 faces and 520 points
  by Manifold and by the grid at all three cells, in both builds; `interior 400` 1,424 and 2,056. Corner error 0 and
  flatness 0 - every corner on its planes to the bit -, the volume right to 0.0001 %, no unresolved place. So a build
  without the libraries does make flat walls and square corners, at a cell of the wall's thickness or less. (These
  rooms lie along the grid's axes; turned ones need a finer cell - the sweep, below.)
- **What lands on the main thread** - the result's first render mesh - is 0.14 to 0.2 ms on `interior 100`, under
  1 ms on `interior 400`, 1.4 to 3 ms on `scatter 100`'s 7,000 to 23,000 faces. A frame is 16.7 ms; whether the
  frame holds 60 fps while the worker builds is round 477's measurement.
- **The cache pays for free-standing groups only.** `scatter 100` after one piece moved: one pile of 25 is built
  again, 6.5 ms against 13.6 ms for all by Manifold, 6.7 against 16.5 by the grid at 0.1 m (7.9 and 8.9 ms until
  the mesh can be drawn). In an interior it saves
  nothing: `moved` equals `ms / build`.
- **Pieces that all cut each other** (`heap 100`) are the boolean's worst case and not the grid's: 131 ms by
  Manifold, 47 ms by the grid at 0.1 m, whose cost follows the surface and not the number of pieces that meet.
- **The grid does not resolve round pieces faceted finer than about two cells, nor parts thinner than a cell.**
  `scatter`'s cylinders (24 sides) and spheres (24 segments, 12 rings) have facets of 3 to 20 cm. At 0.1 m the grid
  leaves 3,057 unresolved places on `scatter 100` (Manifold: 1): small faces where merged ones should be, corners
  half a metre or more from the crisp result's in places, the volume 2 % off at 0.2 m, 0.2 % at 0.1 m and 0.02 % at
  0.05 m. The mesh is closed all the same, and its flat faces are flat to float rounding (2e-6 m).
- **The first build in a process** costs 15.5 ms by Manifold (11.2 after it) and 46.5 / 48.3 ms by the grid (41 / 50
  after it): no cold cost to name in the job tray. **Called from the main thread** with every thread the build takes
  about the same time (12.3 ms; 40.2 / 46.7 ms): the worker thread costs nothing.
- **A blended pile** - a Blend radius of 0.25 m on every fifth piece of `scatter 100`, by the grid - is closed at
  every cell: 17.5 / 34.9 / 114.8 ms at 0.2 / 0.1 / 0.05 m (15.9 / 46.1 / 150.1 dependency-free). Blended faces lie
  in no plane and are not merged, so the mesh grows as the cell shrinks: 8,600, 25,300 and 87,000 faces.
- **Half of the field path's time is the face maker** (20.5 of 41.2 ms on `interior 100` at 0.1 m). It runs on one
  thread; the grid's half is spread over the pool.

**The sweep** - 2,000 arrangements a kind on each path: boxes of a floor plan on a quarter-metre grid (shared faces,
flush cuts and touching cutters are the rule there), the same boxes turned as a whole by an odd angle, and any pieces
(turned, scaled to slivers, mirrored, sheared, tiny, huge, not finite). A **problem** is a result that is open,
pinched, inside out or has two flat faces on top of each other: **0 on both paths, and no build refused.** What is
left has columns of its own:
- crisp: a flat face of three points in a line in 2 arrangements of boxes and in 6 of turned boxes (a cut flush
  along a face's edge leaves the outline touching its hole along that edge), with 3 and 6 unresolved places; among
  any pieces 45 arrangements with a face of no area, 1 with a small face on a neighbour, 113 unresolved places;
- field at 0.08 m, boxes along the grid: 80 unresolved places in the 2,000 arrangements, 2 arrangements with a small
  face on a neighbour, 1 with a face of no area;
- field at 0.08 m, the same boxes turned: 14,895 unresolved places, 42 and 12 arrangements. A turned box needs a
  finer cell than one along the grid: at 0.04 m - a sixth of the boxes' quarter metre - 200 arrangements leave 33
  unresolved places where 0.08 m leaves 1,629;
- field at 0.08 m, any pieces: 56,945 unresolved places, 185 and 56 arrangements.

Among any pieces 936 are skipped by name on either path (not finite, no size, too small for where they lie).

**What it decides (ADR 0128).** The crisp path stands: 11.3 ms of the 100. The field path stands for blended
clusters: closed at every cell, 35 / 46 ms at 0.1 m. For crisp clusters in the dependency-free build the field path
stands by the ADR's own rule - `interior 100` at a cell of half the wall is flat, square, has no unresolved place and
is drawn 48.6 ms after a door moved - so the exact boolean of our own (the ADR's option B) is not built. Its limits
are the rows above: a cell of a third to a half of the thinnest part for rooms along the Blockout's axes and of about
a sixth for turned ones, facets of two cells or more for round pieces, and 400 pieces at 0.1 m outside the budget.
Round 477 gives the Blockout its Field Cell setting and has the Inspector name the unresolved places.

### The Blockout object, live (round 477)

Round 477 puts the kernel behind an object in the editor (ADR 0129): the pieces are hashed in the frame, the build
runs on a worker, and the main thread only lands its result. The row: `interior 100` as a Blockout in a headless
editor with workers on, one door moved 2 mm a frame for 120 frames, a frame stepped every 16.7 ms
(`BLENDITY_BLOCKOUT_LIVE=1 blendity_stress --only blockout`). `frame` is the editor's whole frame - the hash of 100
pieces, a landing when one came back, the views; `move to landing` runs from the first move the mesh had not yet
shown to the frame that shows a mesh at least that new. Release builds, this machine, 2026-11-10 20:07-20:09 with
nothing else building or running (the machine at 1 % before the runs; Pass 22 had just ended its own); each build
run three to four times, the range given.

| Build, path | frame median ms | frame worst ms | move to landing median ms | worst ms | landings in 120 frames | main-thread builds | verdict |
|---|---|---|---|---|---|---|---|
| with Blender's libraries, exact (Manifold) | 3.0 - 3.2 | 3.5 - 4.8 (45.6 in the first run of four) | 3.0 - 3.4 | 40 - 48 (101 in that run) | 108 - 110 | 0 | ok (OVER in that run) |
| dependency-free, the grid at 0.1 m | 1.0 - 1.1 | 10.7 - 12.2 | 47.9 - 48.3 | 83 - 96 | 30 - 31 | 0 | ok |
| either, a newer snapshot cancelling the running build (not shipped) | 0.9 - 1.2 | 1.6 - 3.6 | none | none | 0 | 0 | OVER |

- **The frame never waits for a build:** no kernel call on the main thread, in either build. A frame without a
  landing is about 1 ms; a frame with one is about 3 ms with the libraries and up to 12 ms without (the grid's
  result takes longer to land - not attributed this round).
- **The mesh follows a drag:** with the libraries a new mesh nearly every frame; without them one every fourth
  frame, 48 ms behind the hand - the kernel's 48.6 ms of round 476.
- **One run of the libraries build's four had a 45.6 ms frame** (and with it a 101 ms landing). It did not come back
  in the next three runs; nothing else ran. It is in the table as seen, not explained.
- **Why a running build is not cancelled:** the last row. A piece moved every frame starts a build 60 to 116 times and
  lets one land; the mesh stands still until the piece rests (ADR 0129, decision 6).

## Pass 21: SideRail's bake, measured by its noise (rounds 463-466)

Round 463 adds the measure (`lightmap_noise`, `lighting noise`, `unity_compare.py --noise`, the `lightmap_quality` columns grain and
blotch); rounds 464-466 each add a row at the same bake time. The baseline is SideRail at today's main on the card (every texel
gathered there), Lighting Mode Subtractive, at its LightingSettings asset (40 texels a unit, 32 direct and 1024 indirect samples, 2
bounces): 2 pages of 2048 px, 820,031 texels, 881 M rays, the A-Trous filter. Chain 463 (17:08-17:15, nothing else building). The
first four stations are Pass 19's; `side_bar_high` and `side_tunnel_eye` are the owner's two views of the side tunnel (matched by eye
to their screenshots of 2026-11-08), where the blotches are.

| round | change | bake s (lightmaps s) | grain (page 0 / 1) | blotch (page 0 / 1) | MAE / SSIM: spawn, spawn_back, floor, ahead | side_bar_high | side_tunnel_eye |
|---|---|---|---|---|---|---|---|
| 466 | the denoiser driven by measured noise | 39 (36.5; filter 2.3) | 0.382 (0.30 / 0.85) | 0.251 (0.20 / 0.55) | 3.53/0.846, 1.35/0.773, 3.04/0.844, 2.25/0.936 | 6.64 / 0.863 | 5.97 / 0.885 |
| 465 | Owen-scrambled Sobol samples (and the filter's edge-stop at samples^-0.75) | 39 (36.6; filter 2.1) | 0.513 (0.42 / 1.06) | 0.273 (0.22 / 0.58) | 3.55/0.843, 1.24/0.790, 3.35/0.817, 2.29/0.934 | 6.75 / 0.853 | 6.10 / 0.876 |
| 464 | a light tree picks the emitters (texel samples, camera first hits) | 39 (36.3; filter 2.1) | 5.46 (0.41 / 17.5) | 1.24 (0.10 / 3.99) | as 463 | 6.73 / 0.854 | 6.06 / 0.876 |
| 463 | baseline (no change to the bake) | 39 (35.5; filter 2.3) | 5.46 (0.41 / 17.5) | 1.24 (0.10 / 3.99) | 3.57/0.843, 1.30/0.791, 3.35/0.818, 2.32/0.933 | 6.73 / 0.854 | 6.06 / 0.876 |

Page 1's grain is carried by rare very bright texels - the sparse dots of `noise_worst_*.png`: emitter samples and lights kept by
chance, which skip today's firefly clamp - the spots on the side tunnel's sofas and floor in the two views. `lightmap_quality`
(round 421's settings; round 464's light tree: `tunnel_lamps` grain 0.1122, blotch 0.0253, RMSE 0.143 at 2,305 ms against 0.1330 /
0.0274 / 0.154 at 2,218 ms by power - SideRail itself unchanged, its noise being the chance-kept point lights - round 484 measured otherwise: with every light kept its noise is the same, see Pass 24): room grain 0.0102 / blotch 0.0036, corridor 0.0049 / 0.0015, courtyard 0.0083 / 0.0025, and the new
`tunnel_lamps` 0.1329 / 0.0274 (relative RMSE 0.154 against its 16x reference, bake 2,218 ms).

## Pass 19: Pass 18's open items (rounds 447-459)

### Pass 19 in one table (round 457)
This machine (AMD Ryzen, RTX 4070 SUPER, Windows 11), the build with Blender's libraries; before is Pass 18's end
(round 446 / 444), after is the pass's last build (round 459), with nothing else running. The pass built the plan's
rounds 447-456 and two the plan did not have: 458 (the halves of 447-449 left unbuilt) and 459 (found while chasing 452's
result).

**The views against Unity's** (windowed, ms a frame on the card; `tools/dev/views.py`):

| view | Pass 18's end | after Pass 19 | Unity |
|---|---|---|---|
| 50,000 cubes, Scene view | 61.3 | **33.1 / 33.5** (round 458's build, two runs; 47-62 before it; target < 25 not met) | - |
| Shinano, Scene view | 4.64 | **3.8 / 3.9** (round 458's build, two runs; round 449's build read 5.3-5.5 in an earlier session: the spread of one machine; target <= 3.3 not met) | 2.2 |
| Shinano's static overlays | 1.15 | **0.19** (round 449's build) | - |
| 50,000 cubes' overlays | 14.8-19.8 | **1.7-2.6** (round 449's builds) | - |
| Shinano's UI | 2.0-2.8 | 2.8 (3.2 in round 449's final build): not reduced | - |

The UI's reuse was dropped (round 458): an idle frame does not run in a window, so the cost sits on frames that redraw for
a reason (an orbit), and replaying the draw list gained nothing in a real window. The gain needs a per-window redraw (only
the Scene view's rect re-run when only the camera moved). Instances are kept only in plain scenes (no baked, see-through,
volume, highlighted or live-procedural item): Shinano and SideRail keep nothing of them. The Scene + Game view and the
50,000 cubes' idle frame were not re-measured.

**The freezes:**

| | Pass 18's end | after Pass 19 | budget |
|---|---|---|---|
| SideRail, the first frame after the import | 698 ms | 366 ms (round 447: the files off the frame) -> **101 ms** (round 458: meshes streamed; 351 ms was its re-measure of the build before it) | 50 ms (not met) |
| SideRail, until every texture shows | in the first frame | 1.35 s over ~425 frames, no frame waits for a file; the longest frame while they land 69-77 ms | 50 ms (over) |
| SideRail, until every mesh is on the card | in the first frame | ~0.7 s over 49 frames, 4 ms of first-use work a frame; the longest drain frame 73 ms | 50 ms (over) |
| Enter Edit Mode on the 500k sphere | 96.3 ms | 96.5 ms (114.4 in a second run; "The baseline" below) | 100 ms |

What remains in the 101 ms first frame is the cold instance gather (40 ms) and the first item's upload.

**The bake against ADR 0113** (SideRail, Blendity's own Generate Lighting; MAE / SSIM / grid correlation; target
MAE <= 4, SSIM >= 0.90, grid >= 0.95):

| station | Pass 18's end (round 444) | rounds 452 + 453 | after rounds 455 + 459 |
|---|---|---|---|
| spawn | 3.69 / 0.809 / 0.898 | 3.21 / 0.903 / 0.922 | **3.57** / 0.843 / 0.869 |
| spawn_back (dark) | 1.43 / 0.777 / 0.129 | 1.05 / 0.895 / 0.768 | **1.30** / 0.791 / 0.669 |
| floor | 4.25 / 0.771 / 0.974 | 4.99 / 0.879 / 0.956 | **3.35** / 0.818 / **0.961** |
| ahead | 3.06 / 0.884 / 0.958 | 3.17 / 0.939 / 0.876 | **2.32** / **0.933** / 0.948 |
| the bake | 74 s | 36 s | not timed in the chain |

| lightmap pages against Unity's (`unity_compare.py pages`) | side tunnel | main tunnel | all pages MAE / SSIM |
|---|---|---|---|
| round 451 (the first measurement) | 4.06x Unity's light | 2.15x | 18.27 / 0.592 |
| rounds 452-453 (the Indirect Multiplier) | 4.85x | 3.20x | 20.47 / 0.545 |
| **round 459 (lights at the project's linear intensity)** | **2.34x** | **2.24x** | **10.12 / 0.677** |
| round 459, multipliers forced to 1 (a measurement) | 1.83x | 1.80x | 8.77 / 0.724 |

ADR 0113's target is **still not met**: MAE is under 4 at all four stations for the first time, but SSIM is under 0.90 at
three (spawn 0.843, spawn_back 0.791, floor 0.818) and the grid correlation under 0.95 at three (only the floor, 0.961, passes). What the pass learned:
- Round 451's split said the whole error lives in the lightmaps (probes and reflections 0), and the pages put the
  excess at the side tunnel (2.3-2.6x Unity's light) and the main tunnel (1.15-1.25x).
- Round 452 applied Unity's per-light Indirect Multiplier and the pages got *worse* (4.06x -> 4.85x): SideRail's 20
  FootLights bounce at 3 (`m_BounceIntensity`), which exposed the real fault rather than causing it.
- Round 459 found the fault: SideRail's project has `m_LightsUseLinearIntensity: 1` and Blendity took every Unity
  light's colour x intensity in gamma. Read at the project's setting (ADR 0099 amended), the side tunnel 4.85x -> 2.34x,
  the pages' MAE 20.47 -> 10.12, SSIM 0.545 -> 0.677; the big surfaces now sit at Unity's light (the service tunnel's
  floors 1.0x, the low tables 1.03x).
- Rounds 453 (the sky in the probes, shared light picking), 454 (four mask lights, Distance Shadowmask, masks exported),
  455 (SH deringing, Light Probe Groups as objects) are right on their own scenes and cannot change SideRail: it has no
  light probes and no Mixed lights.
- The station SSIM fell at three stations (from rounds 452-453's intermediate 0.88-0.90 to 0.79-0.84; every station is above Pass 18's end,
  0.77-0.88) while the MAE and the pages improved: open.

**The drift (round 450):** none found. Built at every Pass 18 round boundary and timed in turn, no build and no switch
(`BLENDITY_VIEW_OFF=sh,lv,mask`) was consistently slower; one binary's medians spread up to 1.7x in a session (the Sky
world 7.0-12.1 ms), so wall time per frame cannot see a difference under ~40 %. Pass 18's +8-18 % was inside it.

**The soak (round 456):** a running 4096 x 4096 surface's planes **738 -> 403 MB** (44 -> 24 bytes a texel when no layer
writes cover, metallic or emission; 28 with a metallic layer), and a texture used only for its albedo holds one image
instead of six. The soak's whole working set (Pass 18's end 521 MB at minute 1) was not re-run.

**The baseline** (`stress/results/baseline.md`, refreshed from round 459's build, 15 sections, `tools/perf_suite.py`) against round 446's: the full run found 14 rows over 20 %, most of them one longest frame under ADR 0105's 50 ms (the imports' 50k-sphere obj / fbx / stl / ply 3.8 / 4.2 / 0.9 / 4.3 -> 8.0 / 6.8 / 4.1 / 6.0 ms, the filters' Pixelate, Chromatic Aberration and Lens Distortion) and the world stand-in's views (5.6 -> 9.3 ms, Scene + Game 10.8 -> 14.6). Run alone (the precedent of rounds 434 and 446, kept in the baseline) the stand-in is **5.5 / 10.3 ms** (5.6 / 10.8 before): flat. The GPU editor frames are within the spread of round 446's: moving an object 4.41 -> 4.59 ms (+4 %), playing 5.40 -> 3.73, the Sky world 8.00 -> 7.27, the Gradient world 7.68 -> 7.19, glass in shaded shading 16.14 -> 13.00 (one binary spreads up to 1.7x here: round 450). Rows to read twice:
- Enter Edit Mode on the 500k sphere: 96.5 ms in the full run, 114.4 ms (OVER the 100 ms budget) in the second.
- **Bake Textures' longest frame 7.2 -> 44.6 ms and 29.5 ms** in the two runs - twice, so not noise; under the budget, not attributed to a round (open item 9).
- **The Materials window's next frame 39.5 -> 66.8 ms** (the Operations section; over 50 ms): not attributed.
- **Generate Lighting on the worldlike stand-in 2.96 s over 1,949 frames -> 0.40 s over 243** (the same 180 parts at 2 texels/m): seven times faster, **unexplained** - the rounds' specs name no change to this stress scene; the likeliest candidates are the bake's GPU gather and its texel validity (430, Pass 17) and round 440's island charts, none of them confirmed here. Likewise the SideRail bake's 74 s at Pass 18's end -> 36 s at round 451's first measurement, before any Pass 19 bake round: its cause is not attributed (the same code, a quieter machine, or both).
- Quad Remesh to 4,000 faces 2.38 -> 3.58 s (3,602 frames, longest frame 2.7 ms): not attributed.
(Undo of the 10,000 cubes' delete is not over 20 %: 23.3 -> 24.9 ms.)

**What Pass 19 built:** 447 textures stream in after an import; 448 instanced draws; 449 the static overlays kept; 450 the
drift, attributed; 451 the stations' error split, the reflection probes captured from the lit scene; 452 Unity's Indirect
Multiplier; 453 the sky in the probes, shared light picking (ADR 0116 amended); 454 four mask lights, Distance Shadowmask,
masks exported and imported (ADR 0118); 455 SH deringing, Light Probe Groups as objects (ADR 0119); 456 a running
surface's planes; 458 kept instances and meshes streamed; 459 lights at the project's linear intensity (ADR 0099
amended).

**Per-round wall time** (rounds started -> published, from the pass's time log): the 12 built rounds took 15.0 h
(22:00 on 11-07 to 13:00 on 11-08), **1.25 h a round** against Pass 17's ~1.3 and Pass 18's ~1.6. The write-up (457) is excluded from Pass 19's 12 and was included in Pass 18's, which flatters Pass 19 slightly. The pace was not even:
nine rounds were published by 05:10 (7.2 h, 0.8 h a round); the last three (454's macOS-only failure and republish, and 455
with 459, whose investigation was 2.2 h) took the other 7.8 h. Taking out the 3.8 h between the last chain finishing and
the last publish - the log does not say what filled it beyond the macOS fix and the owner's rule that every pull request
targets main - it is 0.94 h a round. The changes that were meant to help: chains batched (five chains for 12 rounds, 16-21
min each (the 447-449 chain is not timed in the log), against one per round: about 2 h saved by estimate), the review before the chain (it found should-fix items in
every round it ran on, including a card crash in 458, so the chains ran green), and agents in worktrees (below). One
conclusion: 1.25 h against ~1.3 and ~1.6 is within what the pass's mix explains (one pass, rounds of different size, 447-449
counted although 458 finished their halves), not a measured gain.

**Parallel agents** (447, 448, 449 and 453 were also drafted in a worktree, C:/blwt448, so five units in all; the owner's pending decision on CLAUDE.md's "Run agents one after another; don't fan out"; the line
is unchanged). Work that ran as an agent in its own worktree beside main-tree rounds, against the sequential rounds:

| round | where | wall time | review found |
|---|---|---|---|
| 451 | agent, own worktree, beside 450 and 456 | agent 31 min; review 10 min after; fixes 20 min; into the tree 75 min after the start | seven fixes (the `direct` component and Baked lights, back faces in the probe capture, Mixed light falloff, cancel, `lighting save`, the page compare's infinities, `--components` with the path tracer) |
| 456 | agent, own worktree, beside 450 and 451 | agent 29 min; review 4 min after; fixes 25 min; into the tree 65 min after the start | should-fix items (not itemised in the log) |
| 452 + 453 | one agent, own worktree, beside 458 | agent 46 min (two rounds); review 02:25; re-review approved 02:48 (1.8 h before the batch's chain with 458) | changes requested, then approved |
| 459's investigation | agent, side worktree, beside 454 and 455 | 2.2 h (05:20-07:30); found the linear-intensity fault | its fix went through the main tree's review (review fixes are in its spec) |
| 450 (main tree, for contrast) | the main session | 22:02 to review 22:58: 56 min (a 10-min A/B timing inside) | not logged |
| 454 (sequential) | the main tree | spec 05:05 -> chain done 06:50: 1.75 h | three should-fix items |
| 455 (sequential) | the main tree | spec 06:05 -> chain done 09:11: 3.1 h (the implementer started 07:10) | no blockers |
| 458 (agent in the main tree beside 452/453's worktree) | main tree | 02:00 -> chain done 04:55: 2.9 h | a card crash; the UI replay dropped |

What the data says, with its limits: the worktree units (451, 456, 452-453, 459's investigation) produced finished, reviewed work in 65-75 minutes (451,
456), 49 minutes for two rounds (452-453) and 2.2 hours for an open investigation (459) while the main session worked on
other rounds, so by estimate about 4-5 of the pass's 15 hours were overlap. There were **no merge conflicts** and no
round was found to need redoing because of another running beside it (not checked beyond the log); the costs were machine
contention - round 454's chain went red in both Windows suites on a livelink timing check while 459's agent was baking
SideRail in C:/blwtside (green when run alone), and round 450's A/B drift timing (22:35-22:45) overlapped the fix windows
of 451 and 456, which may be part of the 1.7x spread that round measured - the merging itself (14 min for 451, 7 for 456, the bake merge before
the 458 + 452 + 453 chain), the patch tooling (`split_rounds.py`, `segments.sh`), and attention, since each agent needed
its own board line and review. Token cost per agent was not logged, so no cost comparison is possible. Every one of these
rounds was file-disjoint from the rounds beside it (451: tools and the reflection probe; 456: the texture code; 452-453: the
lightmapper and probe files while 458 held the views; 459: `lights_gamma` and `unity_scene`), which is what the research
supports: Perry, Siy & Votta (2001, "Parallel changes in large-scale software development: an observational case study",
ACM TOSEM 10(3)) found concurrent changes to the *same* files cost faults and conflicts, so the safety condition is
disjoint files. That the overlap is *worth it* rests only on this pass's small sample (five units, one machine, rounds
chosen for being self-contained, so a selection effect); it does not show the rule would pay on rounds that share files.

**Open, ranked** (for Pass 20):
1. The UI's per-window redraw: Shinano's UI is 2.8 ms of its 3.8-3.9 ms (Unity's 2.2); only the Scene view's rect needs
   re-running when only the camera moved.
2. Kept instances for baked and see-through scenes (Shinano, SideRail keep none), and the 50,000 cubes' remaining 33 ms
   (the frame's `scene` 26 ms, 11 of it the views' card part).
3. Double-buffered uploads and the cold gather, to bring the first frame after a big import under 50 ms (101 ms now; the
   texture and mesh streams' longest frames 69-77 ms).
4. The bounce is too strong with Unity's own Indirect Multipliers (SideRail's FootLights at 3): 10.12 / 0.677 against
   8.77 / 0.724 with them at 1.
5. The stations' SSIM fell from rounds 452-453's intermediate 0.88-0.90 to 0.79-0.84 at spawn, spawn_back and floor while MAE
   and the pages improved - why (every station is still above Pass 18's end: 0.77-0.88).
6. Round 452's unbuilt ideas: per-component filtering (direct / indirect / AO with their own filter and radius, read
   from Unity's LightingSettings), Unity's per-renderer Stitch Seams, charts sized per island by Scale In Lightmap.
7. Writing Light Probe Groups (and probes moved in Blendity) back to Unity: an export writes the original document.
8. The path-traced reflection-probe fallback (no lightmaps) still bounces the lights without the Indirect Multiplier.
9. The refreshed baseline's unexplained rows: Bake Textures' longest frame 7.2 -> 29.5-44.6 ms, the Materials window's next
   frame 39.5 -> 66.8 ms (over 50), the worldlike Generate Lighting 2.96 s -> 0.40 s (faster, why), Quad Remesh 2.38 -> 3.58 s,
   the SideRail bake's 74 -> 36 s.
10. Enter Edit Mode on the 500k sphere: 96.5 / 114.4 ms against the 100 ms budget (the Edit Mode render mesh is still built in
    the frame).
11. Not re-measured in Pass 19: the soak's whole working set, the Scene + Game view, the 50,000 cubes' idle frame, round
    453's guard probe row (courtyard error against a reference).
12. ADR 0099's amendment (lights read at the project's linear intensity) awaits the owner's confirmation.
13. Not measurable on this machine (docs/tasks/0409; Pass 18's item 6, carried): 4K windows, the laptop, VR / Quest, AMD /
   Intel cards, Linux / macOS with Blender's libraries, input latency, a cold shader cache, OptiX / MoonRay, Unity timed
   per step.

## Pass 18: Pass 17's open items (rounds 435-446)

### Pass 18 in one table (round 446)
This machine (AMD Ryzen, RTX 4070 SUPER, Windows 11), the build with Blender's libraries; before is Pass 17's end
(round 434), after is round 444's build, measured with nothing else running.

**The views against Unity's** (windowed, ms a frame on the card; `tools/dev/views.py`):

| view | Pass 17's end | after Pass 18 | Unity |
|---|---|---|---|
| Shinano, Scene view | 7.52 (hashing 0.98) | **4.64** (hashing 0.12) | 2.2 |
| Shinano, Scene + Game view | 6.17 | **2.79** | 2.5 (Game) |
| 50,000 cubes, Scene view | 100.8 | **61.3** | - |
| 50,000 cubes, an idle frame | not measured | **5.3** (round 436) | - |

**The freezes:**

| | Pass 17's end | after Pass 18 | budget |
|---|---|---|---|
| Enter Edit Mode on the 500k sphere | 116-117 ms | **96.3 ms** | 100 ms |
| A cold path-traced F12's start (SideRail) | 861 ms | **47 ms** (textures loaded on a worker) | 50 ms |
| The first frame after SideRail's import | 698 ms | 698 ms (open: the textures decoded and sent in it) | 50 ms |

**The bake against Unity's** (SideRail, Blendity's own Generate Lighting; MAE / SSIM / grid correlation; ADR 0113's
target MAE <= 4, SSIM >= 0.90, grid >= 0.95):

| station | Pass 17's end (round 430) | after Pass 18 (round 444) |
|---|---|---|
| spawn | 3.71 / 0.812 / 0.899 | 3.69 / 0.809 / 0.898 |
| spawn_back (dark) | 1.37 / 0.772 / 0.360 | 1.43 / 0.777 / 0.129 |
| floor | 4.36 / 0.747 / 0.974 | **4.25 / 0.771** / 0.974 |
| ahead | 3.06 / 0.883 / 0.958 | 3.06 / 0.884 / 0.958 |
| the bake | 85 s | 74 s |

ADR 0113's target is **still not met**: MAE at three of four stations, SSIM at none. Only the directional strength
(round 438) moved the stations (the floor's SSIM 0.747 -> 0.773). Emitters, island charts and seams, the sky's
importance sampling and light picking (439-441) measured right on the synthetic guard and left SideRail flat. SideRail
has no Mixed lights and its lighting file predates L2 probes, so Shadowmask / Subtractive (444) and the probes (442)
can't change it. What still separates the stations from Unity's lightmaps (SSIM 0.87-0.95 there) is open: Unity's
denoiser and texel filtering, chart placement within a page, and the reflection probes' content.

**The synthetic guard** (`blendity_stress --only lightmap_quality`, relative RMSE): room 0.016, corridor 0.008,
courtyard 0.060 - as at round 434 (the rounds' own scenes: an unlit sign 0.020 -> 0.0003, an HDRI's bright patch 4.46 ->
0.10, 40 lamps the same light from 49k shadow rays instead of 224k, a sphere's seam step 1.85 % -> 0.24 %, a probe's
error against N.L 0.132 -> 0.023).

**The soak:** the working set 699 -> **521 MB** at minute 1 (seed 4242), the procedural-texture cache bounded; left, a
running 4096 x 4096 surface's 738 MB of planes.

**What Pass 18 built:** a scene-wide change counter (435, ADR 0115); the idle frame (436); the Edit Mode cage and a cold
F12's start (437); directional strength (438); emitters (439); island charts and seams (440); the sky's importance
sampling and light picking (441); L2 SH probes and tetrahedral interpolation of Unity's probes (442, ADR 0116); VRChat
Light Volumes in Blendity's views (443); Shadowmask and Subtractive (444, ADR 0117); the soak's memory accounts and
bound (445).

**The baseline** (`stress/results/baseline.md`, refreshed from this build, 15 sections) against round 434's: in the full
run the world stand-in's views (5.5 -> 10.9 ms) and four GPU editor-frame rows (+26-34 %) were over 20 %; run alone, the
stand-in is 5.6 / 10.8 ms (5.5 / 9.5 before) and the GPU editor frames +8-18 % (playing 4.57 -> 5.40, the Sky scene
6.89 -> 8.00; glass in shaded shading flat) - under 20 %, a drift not attributed to one round (the views' shaders gained
Light Volumes, SH probes and the mask in 442-444). The baseline keeps the standalone runs for those two sections.
Responsiveness: three longest frames up (Bake Mesh Maps 5.9 -> 8.1, Bake Textures 5.9 -> 7.2, F12 of the stand-in 4.2 ->
5.3 ms) and the 50k-sphere FBX / PLY imports' 1.0 -> 4.2 ms, all far under ADR 0105's 50 ms.

**Open, ranked:**
1. The bake's SSIM at SideRail (above); Unity's per-renderer Stitch Seams and Scale In Lightmap per island; the probes
   don't sample the sky or pick lights.
2. The first frame after a big Unity import (698 ms): textures that stream in after it.
3. Shinano's Scene view at 2.1x Unity's (its UI 2.0 ms, overlays 1.1); 50,000 cubes' instances, render call (instancing)
   and overlay commands (14 ms).
4. The GPU editor frames' 8-18 % drift (above): attribute it per round.
5. ~~Four Shadowmask lights per texel, Distance Shadowmask, exporting the masks~~ - built in round 454 (ADR 0118); SH
   deringing; Light Probe Groups as objects; a running surface's planes.
6. Not measurable on this machine (docs/tasks/0409): 4K windows, the laptop, VR / Quest, AMD / Intel cards, Linux /
   macOS with Blender's libraries, input latency, a cold shader cache, OptiX / MoonRay, Unity timed per step.

### The GPU frames' drift, attributed (round 450)
Pass 18's baseline read four GPU editor-frame rows 8-18 % over Pass 17's end. Built at each Pass 18 round boundary and
timed three times each in turn with nothing else running (`--only editor_render`, median ms / frame):

| build | moving an object | playing | Sky world | Gradient world |
|---|---|---|---|---|
| round 434 (Pass 17's end) | 4.82 | 4.85 | 7.10 | 7.28 |
| round 441 | 4.74 | 5.02 | 7.30 | 7.62 |
| round 446 (Pass 18's end) | 5.12 | 4.54 | 6.85 | 6.81 |
| round 450 | 4.49 | 3.96 | 6.07 | 5.80 |
| round 450, SH / Light Volumes / Shadowmask compiled out | 4.42 | 5.52 | 7.39 | 6.29 |

The last row is warm runs (a variant's first run compiles its shaders cold). The same binary's medians spread by up to
1.7x within a session here (round 434 run five times: the Sky world 7.0-12.1 ms), so wall time per frame cannot resolve
under ~40 %: within that, no round and no feature is consistently slower, and Pass 18's +8-18 % was inside the spread.
`BLENDITY_VIEW_OFF=sh,lv,mask` stays for the next attribution, best read with the card's own timestamps
(docs/tasks/0426).

### SideRail's lightmap pages after round 459 (lights at the project's linear intensity)
Blendity's bake of SideRail against Unity's lightmaps object by object (`unity_compare.py pages`; the bake is
deterministic - two runs of one build give the same pages bit for bit). Light ratio = Blendity's light over Unity's,
weighted by chart area:

| bake | side tunnel | main tunnel | all pages MAE / SSIM |
|---|---|---|---|
| round 451 | 4.06x | 2.15x | 18.27 / 0.592 |
| rounds 452-453 (Indirect Multiplier) | 4.85x | 3.20x | 20.47 / 0.545 |
| round 452's multipliers forced to 1 (bisect) | 4.06x | 2.15x | 18.27 / 0.592 |
| **round 459 (lights linear)** | **2.34x** | **2.24x** | **10.12 / 0.677** |
| round 459, multipliers forced to 1 (measurement) | 1.83x | 1.80x | 8.77 / 0.724 |
| round 459 in the chain over rounds 455 + 459 (`--pages`) | 2.34x | 2.30x (lamps left out) | 10.12 / 0.677 |

The stations in that chain (MAE / SSIM / grid correlation; ADR 0113's target MAE <= 4, SSIM >= 0.90, grid >= 0.95):

| station | round 458's chain (rounds 452-453) | rounds 455 + 459 |
|---|---|---|
| spawn | 3.21 / 0.903 / 0.922 | **3.57** / 0.843 / 0.869 |
| spawn_back (dark) | 1.05 / 0.895 / 0.768 | 1.30 / 0.791 / 0.669 |
| floor | 4.99 / 0.879 / 0.956 | **3.35** / 0.818 / 0.961 |
| ahead | 3.17 / 0.939 / 0.876 | **2.32** / 0.933 / 0.948 |

Every MAE is now under 4, but SSIM fell at spawn, spawn_back and the floor: the target is still missed, now on SSIM.
Only round 459 changes SideRail's bake (round 455's groups and window don't apply: it uses Unity's probes). Open: why
the stations' SSIM fell while their MAE and the pages improved.

The big surfaces now sit near Unity's light (the service tunnel's floors 1.0x, the low tables 1.03x, its walls
1.25-1.37x; the bar counter 6.6x -> 1.8x). Still open: the bounce is too strong with Unity's multipliers (SideRail's 20
FootLights bounce at 3). The same round's material fix costs one synchronous re-resolve on the main thread for a
material Generate Lighting freezes (or a render reads) while the views still stream its image: the decode the stream
hadn't done yet, done once there instead (none for SideRail's headless bake).

### SideRail after the Indirect Multiplier (rounds 452-453)
Measured once on rounds 458, 452 and 453 together (only round 452 changes SideRail's bake: it has no light probes for
round 453). MAE / SSIM / grid correlation against Unity; ADR 0113's target MAE <= 4, SSIM >= 0.90, grid >= 0.95:

| station | round 451 | round 452-453 |
|---|---|---|
| spawn | 3.69 / 0.809 / 0.897 | 3.21 / **0.903** / 0.922 |
| spawn_back (dark) | 1.43 / 0.776 / 0.113 | 1.05 / 0.895 / 0.768 |
| floor | 4.19 / 0.772 / 0.974 | 4.99 / 0.879 / 0.956 |
| ahead | 3.03 / 0.883 / 0.958 | 3.17 / **0.939** / 0.876 |
| the bake | 36 s | 36 s |

SSIM rose everywhere (over 0.90 at spawn and ahead), but the floor's MAE rose past 4 and the grid correlation fell at the
floor and ahead: the target is still missed at three stations. The lightmap pages object by object (`--pages`) went the
wrong way: the side tunnel's charts hold 4.87x Unity's light by area (round 451: 4.07x), the main tunnel's 3.28x (2.20x),
all pages MAE 18.27 -> 20.47, SSIM 0.592 -> 0.545. The error is still all in the lightmaps; why the bounce rose is open.

### Kept instances, meshes streamed (round 458)
Windowed on the card with nothing else building (`tools/dev/views.py`, two runs each, against round 447's build), and
SideRail's headless open with `perf frames` (the log line "Every mesh is on the card, N ms after the first was left
waiting"). Instances are kept only in plain scenes (no baked, see-through, volume, highlighted or live-procedural item):
Shinano and SideRail are baked, so their rows do not move from the instances.

| mark | before | after |
|---|---|---|
| 50,000 cubes, Scene view | 47.5 / 62.3 ms | **33.1 / 33.5 ms** (target < 25 ms not met) |
| 50,000 cubes, the frame's `scene` / the views' `gpu` part (the instance gather inside it) | 39.7 / 54.1, 24.2 / 33.0 ms | 26.1 / 26.0, 11.1 / 11.1 ms (`ms_gpu_instances` < 2 ms: not read on its own in this run) |
| Shinano, Scene view (baked: nothing kept) | 3.6 / 4.4 ms | 3.8 / 3.9 ms |
| SideRail, the first frame after the import | 351-366 ms | 101 ms (target < 50 not met: the cold gather's 40 ms and the first item's upload remain; longest drain frame 73 ms) |
| SideRail, the time until every mesh is on the card | all in the first frame | ~0.7 s over 49 frames (4 ms of first-use work a frame, the corner buffer 64 MB from the start) |

The UI's 2.8 ms (Shinano) is not reduced: an idle frame does not run in a window, so the cost is on frames that redraw for
a reason (an orbit); the real gain needs per-window redraw (only the Scene view's rect re-run when only the camera moved).

### Textures stream in (round 447)
Opening a scene decoded every material's image files in the first frame that drew them. Now the views draw the
materials' colours, load the files on a worker, and show the maps as batches land. SideRail, headless on the card, two
runs each (the before build has no `perf frames`: its `perf wait` returned at once and its first frame, decodes and all,
falls inside the final screenshot, so it has no mark):

| mark | before | after |
|---|---|---|
| the `open` command's own stall | 806 / 778 ms | 771 / 852 ms |
| the first frame | not markable | 366 / 367 ms (the meshes up: GPU path 320 ms) |
| the next 5 frames | - | 35.4 / 33.8 ms, longest 8.6 / 10.1 ms |
| until the textures are in | - | 1347 / 1344 ms over 425 / 422 frames, longest 77 / 69 ms |

The open's own stall is the scene's parse and did not move; no frame waits for a file any more (docs/tasks/0423).

### Instanced draws (round 448)
Neighbouring instances of one mesh draw as one call in each pass; 100 cubes of one mesh are 1 call, not 100.

| view (windowed, on the card) | before | after |
|---|---|---|
| 50,000 cubes, Scene view | 80.3 / 62.8 ms | 59.5 / 47.5 ms (final build: 46.7, the card's draw 24.8) |
| Shinano, Scene view | 5.5 ms | 5.3-5.5 ms |

Target under 25 ms **not met**: the CPU's per-frame instance build is now most of the frame (`scene` 40.7 of 46.7 ms);
keeping it is round 458's (docs/tasks/0424).

### The Scene view's static overlays kept (round 449)
The overlays only edits change are recorded once and kept while nothing they read moves (the key, the change counter,
a check every 8th frame).

| view | overlays before | overlays after |
|---|---|---|
| 50,000 cubes, Scene view | 19.8 / 14.8 ms | 2.6 / 1.8 ms (final build: 1.69) |
| Shinano, Scene view | 1.15 ms | 0.19 ms |

Shinano's Scene view stays 5.3-5.5 ms against the target of <= 3.3: its UI is 2.8 ms (3.2 in the final build's run).
Reusing the UI is round 458's (docs/tasks/0425).

### The scene's change counter (round 435, ADR 0115)
Nothing in the scene said "changed", so every view walked every object every frame to find out. Now every edit path
moves one counter and the views keep the scene hash while it holds still (checked by a walk every 8th frame).

| view (windowed, on the card) | before: frame (hashing) | after: frame (hashing) |
|---|---|---|
| Shinano, Scene view | 8.44 ms (0.98) | 6.52 ms (**0.12**) |
| Shinano, Scene + Game view | 6.17 ms (0.96) | 5.09 ms (**0.12**) |
| 50,000 cubes, Scene view | 96.4 ms (4.38) | 92.1 ms (**0.55**) |

The hashing is this round's; the frames' other differences are the card's passes and presenting, which vary run to
run. Gathering (Shinano 1.86, 50,000 cubes 21.9 ms) and the UI are round 436's. The fuzz, checking every frame:
0 changes the counter missed in 6,000 frames.

### The idle frame (round 436)
On the counter: the views' draw items kept (orbiting an unchanged scene gathers nothing), and four per-frame walks of
every object (procedural shapes, Fit to Mesh, focus tracking, the icon pass - 22 ms of an idle frame at 50,000
objects) skipped while nothing changed. Per-window timing found them.

| view (windowed, on the card) | before round 435 | after round 435 | after round 436 | Unity |
|---|---|---|---|---|
| Shinano, Scene view | 8.44 ms | 6.52 | **4.69** | 2.2 |
| Shinano, Scene + Game view | 6.17 | 5.09 | **2.93** | 2.5 (Game) |
| 50,000 cubes, Scene view | 96.4 | 92.1 | **61.7** | - |
| 50,000 cubes, idle frame | not measured | 14.5 | **5.3** | - |

Open: Shinano's Scene view is 2.1x Unity's (its UI 2.1 ms, overlays 1.1); at 50,000 cubes the card's instances
(12 ms) and render call (12 ms) - one mesh drawn 50,000 times, which instancing would draw once - and the overlay
commands (13 ms).

### The two freezes (round 437)
- **Enter Edit Mode on the 500k sphere** (the CPU cage): 115-123 -> **98-110 ms**, an Edit Mode frame 70 -> 43-54 ms.
  The cage's commands are prepared straight into the batch (not a million-command array zero-filled and copied twice a
  frame); an opaque dot's inside is written, not blended. At ADR 0105's 100 ms, not safely under: the 34 ms Edit Mode
  render mesh is still built in the frame.
- **The 698 ms frame while SideRail path-traced** was the first frame after the open: its textures decoded (1.2 s) and
  sent to the card (0.57 s) in one frame. A warm path-traced F12: longest frame 34 ms. A cold F12's start now loads its
  textures on a worker first (861 -> **47 ms**); a `.scene` opened on a worker decodes its textures there.
- **Open:** a Unity scene import's first frame (textures decoded and uploaded in it) - textures that stream in after the
  first frame; the card's uploads spread over frames.
- `perf mark` now names the longest frame's parts (over 5 ms) - "the longest 577.7 ms (Scene view 573.9, GPU path
  568.5)".

## Pass 17: the bake's quality against Unity's (rounds 421-434)

### Pass 17 in one table (round 434)
**The bake against Unity's** - SideRail, Blendity's own Generate Lighting at the scene's own settings, each station
against Unity's render of the same view (MAE / SSIM / grid correlation; ADR 0113's target MAE <= 4, SSIM >= 0.90, grid
>= 0.95):

| station | Unity's lightmaps in Blendity | Blendity's bake, round 421 | Blendity's bake, round 430 (final) |
|---|---|---|---|
| spawn | 3.46 / 0.921 / 0.989 | 5.55 / 0.890 / 0.539 | **3.71** / 0.812 / 0.899 |
| spawn_back (dark) | 1.61 / 0.806 / 0.693 | 2.34 / 0.875 / 0.859 | **1.37** / 0.772 / 0.360 |
| floor | 2.85 / 0.870 / 0.998 | 7.66 / 0.692 / 0.666 | **4.36** / 0.747 / **0.974** |
| ahead | 3.00 / 0.949 / 0.984 | 4.12 / 0.900 / 0.419 | **3.06** / 0.883 / **0.958** |
| the bake | (Unity's own, not timed) | 686 s, nothing on the card | **85 s** (the gather on the card, as the scene asks) |

The light now lands where Unity's does (grid correlation 0.42-0.67 -> 0.90-0.97 on the lit stations) and as bright
(MAE under 4 at three of four, the floor 4.36). **Missed:** SSIM fell at every station (0.81-0.88 at the lit three,
target 0.90) - Unity's lightmaps in Blendity reach 0.87-0.95, so the gap is the bake's fine structure, not the views:
the reflections that round 428 turned right way up, the directional strength (Unity's direction maps are much shorter:
median length 0.12 against 0.74), the chart seams, the exit sign's glow. spawn_back's grid correlation (0.36) is a dark
view's noise floor.

**The synthetic guard** (`blendity_stress --only lightmap_quality`, relative luminance RMSE against 16x the samples):

| scene | round 421 | round 434 |
|---|---|---|
| room (area light) | 0.031 | 0.016 |
| corridor (8 point lights) | 0.015 | 0.008 |
| courtyard (sun and sky) | 0.077 | 0.060 |
| room at 64 / 1024 samples, filtered | 0.033 / 0.031 | 0.021 / 0.014 |
| a box sunk into a floor: the ring's light against the reference | - | 0.998 (784 texels inside, filled) |

**What Pass 17 built for the bake:** the comparison itself (round 421); a denoiser on the noisy light only (423); soft
baked shadows (424); light through see-through surfaces and Unity's legacy falloff for baked lights (425 - SideRail's
lamps had been 1.7-8x off); directional lightmaps (426-427, ADR 0114); reflection probes right way up and
GGX-prefiltered (428); Filamented's specular occlusion (429); texel validity and the bake on the card (430).

**Performance, before -> after** (this machine; the user's SideRail / Shinano copies through bench_world):

| | before Pass 17 | after |
|---|---|---|
| SideRail: Generate Lighting | 686 s | 85 s |
| SideRail / Shinano: Export Unity Package | 18.7 / 7.5 s | 3.2 / 1.7 s |
| Shinano: F12 (raster) | 3.5 s | 1.1 s |
| SideRail: the first `budget pc`, headless | 7.0 s | 1.0 s |
| SideRail: the bake's start (cold textures) | 6.1 s | 0.73 s |
| a 50k-face OBJ / USDA import's landing frame | 69 / 61 ms | 6.9 / 3.4 ms |
| 50,000 cubes: delete all | 365 ms | 28.6 ms |
| SideRail: the Scene view on the card | 10.3 ms (round 420) | 8.1 ms (Unity's 10.0) |
| Shinano: the Scene view on the card | 7.0 ms | 7.5 ms (Unity's 2.2) |
| a 30-minute soak (editor fuzz) | never run | no crash in 194,633 frames (two crashes found and fixed) |

**Open, ranked:**
1. The views re-derive an unchanged scene every frame (Shinano 2.8 ms, 50,000 cubes 28 ms of gathering and hashing):
   a scene-wide change counter, its own round and ADR.
2. The bake's SSIM: directional strength against Unity's divisor, seams (Unity's Stitch Seams), the exit sign's glow.
3. One 698 ms frame while SideRail path-traces; Enter Edit Mode on 500k, 116 ms (budget 100).
4. ~~The soak's 1.1-1.3 GB of working memory~~ - found and bounded in round 445, the running surface's planes 738 -> 402 MB
   in round 456 (below).
5. Shadowmask and Subtractive, L2 SH probes and Light Volumes in Blendity's own views, per-island chart packing - planned
   for Pass 17, not reached.
6. Not measurable on this machine (docs/tasks/0409): 4K windows, the laptop, VR / Quest, AMD / Intel cards, Linux /
   macOS with Blender's libraries, input latency, a cold shader cache, OptiX / MoonRay, Unity timed per step.

### The bake measured (round 421, ADR 0113)
Before Pass 17 every comparison with Unity loaded Unity's lightmaps. Blendity's own Generate Lighting at SideRail's
own settings (40 texels per unit, 32 direct / 1024 indirect samples, 2 bounces) against Unity's render
(`tools/unity_compare.py world ... --blendity-bake`; target MAE <= 4, SSIM >= 0.90, grid correlation >= 0.95):

| station | Unity's lightmaps in Blendity | Blendity's own bake |
|---|---|---|
| spawn | 3.46 / 0.921 / 0.989 pass | 5.55 / 0.890 / 0.539 miss |
| spawn_back (dark) | 1.61 / 0.806 / 0.693 pass | 2.34 / 0.875 / 0.859 pass |
| floor | 2.85 / 0.870 / 0.998 miss | 7.66 / 0.692 / 0.666 miss |
| ahead | 3.00 / 0.949 / 0.984 pass | 4.12 / 0.900 / 0.419 miss |

The bake: 686 s (lightmaps 647.5 s over 820,031 texels and 5.3 billion rays, none on the GPU; reflection probes 38 s;
the landing frame 24 ms). The synthetic guard (`blendity_stress --only lightmap_quality`), relative luminance RMSE
against a reference with 16x the samples (its own random samples): room 0.031, corridor 0.015, courtyard 0.077; the
room unfiltered 0.051 / 0.028 / 0.017 at 64 / 256 / 1024 samples, filtered 0.033 / 0.031 / 0.031.

### The cheap wins (round 422)
| step (bench_world on the user's copies, windowed) | before | after |
|---|---|---|
| SideRail: Export Unity Package | 18,658 ms | 3,241 ms |
| Shinano: Export Unity Package | 7,454 ms | 1,705 ms |
| Shinano: F12 (raster), total / longest frame | 3,514 / 384 ms | 1,134 / 334 ms |
| SideRail: Generate Lighting's longest frame (the start) | 1,056 ms | 807 ms |
| SideRail: the bake's start, headless (cold textures) | 6,083 ms | 728 ms |
| SideRail: the first `budget pc wait`, headless | 7,034 ms | 992 ms |
| The 50k sphere's import landing: OBJ / USDA | 69 / 61 ms | 6.9 / 3.4 ms |

The package compressed a megabyte block a core (zlib's deflate joined pigz-style; Blendity's own in the dependency-free
build), texture sizes from file headers, F12's snapshot skinning only view-shaped items, an import's copies on its
worker, the bake's materials' files decoded on every core before they're frozen. Open: the bake's start is now its
largest texture's decode (round 430 moves the freeze to the worker); Shinano's budget decodes its alpha PNGs.

### The lightmap denoiser (round 423)
| synthetic scene (relative luminance RMSE) | round 421 | round 423 |
|---|---|---|
| room (area light) | 0.031 | 0.019 |
| corridor (8 point lights) | 0.015 | 0.008 |
| courtyard (sun and sky) | 0.077 | 0.055 |
| room at 64 / 1024 samples, filtered | 0.033 / 0.031 | 0.023 / 0.017 |

The filter takes only the gathered light (OIDN's lightmap filter where the OIDN build has it - Blender's doesn't - else
an edge-avoiding A-Trous filter), so a long bake is no longer blurred; the filter costs 505 ms of SideRail's 706 s bake.
SideRail's stations didn't move (spawn 5.62 / 0.887 / 0.544, floor 7.82 / 0.679 / 0.583, ahead 4.17 / 0.897 / 0.397):
their error is brightness, not noise.

### Soft baked shadows and the per-light diagnosis (round 424)
SideRail's dim stations, light by light: 42 of its 70 Baked lights are boxed in by their lamps' meshes (every ray out of
them hits something within 5 cm). At 10 texels per unit and 64 samples:

| station: MAE / SSIM / grid correlation | every surface blocks (now) | back faces let shadow rays through (experiment) |
|---|---|---|
| spawn | 5.61 / 0.876 / 0.494 | 7.92 / 0.861 / 0.913 |
| spawn_back (dark) | 2.18 / 0.880 / 0.884 | 3.37 / 0.850 / 0.897 |
| floor | 7.71 / 0.654 / 0.843 | 24.77 / 0.616 / 0.891 |
| ahead | 4.22 / 0.900 / 0.466 | 9.81 / 0.816 / 0.800 |

The light lands where Unity's does, 1.7-8x too bright; round 425 works out how Unity's lightmapper treats back faces.

### SideRail's lamps in the bake (round 425)
The boxed-in lights shine through Unity's "light profile" spheres: their greyscale textures are alpha (Unity's Alpha
Source, From Gray Scale), and Unity's lightmapper lets light through a transparent material by it. With the alpha read,
the bake's shadow rays passing see-through surfaces and the legacy falloff (10 texels per unit, 64 samples):

| station: MAE / SSIM / grid correlation | round 424 | round 425 |
|---|---|---|
| spawn | 5.61 / 0.876 / 0.494 | 4.71 / 0.877 / 0.866 |
| spawn_back (dark) | 2.18 / 0.880 / 0.884 | 1.87 / 0.834 / 0.734 |
| floor | 7.71 / 0.654 / 0.843 | 4.76 / 0.825 / 0.943 |
| ahead | 4.22 / 0.900 / 0.466 | 3.74 / 0.913 / 0.931 |

At SideRail's own settings (40 texels per unit, 1024 samples): spawn 4.77 / 0.875 / 0.903, spawn_back 1.85 / 0.815 /
0.533, floor 5.06 / 0.828 / 0.975, ahead 3.95 / 0.910 / 0.930 (round 423: 5.62 / 0.887 / 0.544, 2.06 / 0.853 / 0.630,
7.82 / 0.679 / 0.583, 4.17 / 0.897 / 0.397). The bake: 692 s, 690 s with the any-hit test first.

### Directional lightmaps (round 426, ADR 0114)
SideRail at its own settings, now Directional as the scene asks (MAE / SSIM / grid correlation): spawn 4.79 / 0.873 / 0.902, spawn_back
1.85 / 0.814 / 0.528, floor 5.13 / 0.788 / 0.975, ahead 3.96 / 0.908 / 0.929 (round 425: 4.77 / 0.875 / 0.903, 1.85 / 0.815 / 0.533, 5.06 / 0.828 / 0.975, 3.95 / 0.910 /
0.930). The floor's normal map shows more relief under baked light than Unity's render of it: open (compare the
direction's length with Unity's own direction maps).

### The directions against Unity's (round 427)
Unity's own SideRail direction maps: length median 0.117, 90th percentile 0.715; Blendity's 0.865 / 0.976 (round 426),
0.744 / 0.949 with only the direct light pointing (round 427). Floor 5.11 / 0.794 / 0.975 (was 0.788).

### Reflection probes (round 428)
Every probe's map had been upside down since round 401 (both views). Fixed, and GGX-prefiltered mips read with Unity's
roughness-to-mip; built on the bake's worker (16 ms a 128 probe). SideRail: spawn 4.76 / 0.872 / 0.903, spawn_back
1.84 / 0.814 / 0.698 (grid 0.533 before), floor 5.16 / 0.764 / 0.974 (SSIM 0.794 before: the panels now reflect the
lamps; Filamented dims reflections by the lightmap), ahead 3.93 / 0.907 / 0.932.

### Reflections fade in dark corners (round 429)
Filamented's Exposure Occlusion (Lagarde's specular occlusion of the ambient, multi-bounce by f0). SideRail: spawn
3.70 / 0.810 / 0.900, spawn_back 1.34 / 0.771 / 0.861, floor 4.29 / 0.750 / 0.974, ahead 3.14 / 0.882 / 0.948 - MAE
down everywhere (spawn and ahead under 4), SSIM down (open).

### The bake on the card, texels inside geometry (round 430)
SideRail's Generate Lighting **699 s -> 85 s**: its Unity scene asks for the GPU lightmapper, and the gather now goes
to the card (lightmaps 47.8 s, reflection probes 38.4 s). Texel validity (Unity's Backface Tolerance): 17 % of the
texels inside geometry, filled from their charts. Stations: spawn 3.71 / 0.812 / 0.899, spawn_back 1.37 / 0.772 /
0.360, floor 4.36 / 0.747 / 0.974, ahead 3.06 / 0.883 / 0.958.

### Directional strength (round 438, ADR 0114 amended)
A direction's saved length is its direct share raised to 7.25. SideRail's direction lengths over lit texels: median
0.165, 90th percentile 0.701 (Unity's maps 0.117 / 0.715; round 427's 0.744 / 0.949). Stations: spawn
3.70 / 0.813 / 0.899, spawn_back 1.37 / 0.772 / 0.360, floor 4.25 / 0.773 / 0.974 (SSIM 0.747 before), ahead
3.06 / 0.885 / 0.959.

### Emitters, charts and seams, sampling (rounds 439-441)
- A floor under a small unlit sign: error at 16 samples 0.020 -> 0.0003. A floor under an HDRI's bright patch: 4.46 ->
  0.10. 40 lamps: the same light from 49k shadow rays instead of 224k.
- 60 objects on 128-texel pages: 33 pages of island charts against 45 of squares; a sphere's seam step 1.85 % -> 0.24 %.
- SideRail against Unity: spawn 3.69 / 0.809 / 0.898, spawn_back (dark) 1.43 / 0.777 / 0.129, floor 4.25 / 0.771 / 0.974, ahead 3.06 / 0.884 / 0.958 (MAE / SSIM / grid; round 438: 3.70 / 0.813, 1.37 / 0.772, 4.25 / 0.773, 3.06 / 0.885) - flat within run-to-run noise: ADR 0113's SSIM target still missed at three stations. The bake 91 s (lightmaps 52.3 s on the card, the filter 2.1 s).

### The views against Unity's (round 431) and the suite's comparison (round 432)
| view (ms a frame on the card) | Blendity | Unity |
|---|---|---|
| Shinano, Scene view | 7.52 (gathering 1.83, hashing 0.98) | 2.2 |
| SideRail, Scene view | 8.11 | 10.0 |
| SideRail, Scene + Game view | 10.96 (card passes 4.76, presenting 3.37) | 4.8 (Game alone) |

Shinano's gathering and hashing re-derive an unchanged scene: caching them safely needs a scene-wide change counter
(open). The only quick-suite responsiveness row over budget: Enter Edit Mode on the 500k sphere, 116 ms (budget 100;
the CPU's first cage frame). `tools/perf_suite.py` now matches rows by section, table and row; CI compares its quick
stress with a per-runner baseline when one is committed (`--compare`, warnings).

### The baked pass's mask (round 454, task 0430)
The shadowmask has its own RGBA8 attachment beside the baked pass's 32-bit plane (the six-bit code in the plane's w could
not hold four 8-bit channels): **4 bytes a pixel per view slot** - 8.3 MB at 1920 x 1080, 33.2 MB at 3840 x 2160 - made
with the baked plane the first frame a view draws a lightmap or probe, freed with it on a resize. A mask page on the CPU
is 16 bytes a texel (the colours and `Lightmap::alpha`; 12 before) and on the card a float texture as every page.

### The soak's memory (round 445, task 0421)
`perf memory` and the soak's `holds:` lines name each subsystem's bytes. The 1.1-1.3 GB was a 4096 x 4096 procedural
surface (`BLENDITY_FUZZ_SEED=4242`): **738 MB** of planes on its worker while it evaluates, then **448 MB** of images in
the procedural-texture cache, which had no limit. Before: 570-650 MB of the working set in no account at minute 1 (the
working set 699 MB, flat); after: the cache counted (448 MB), 51-59 MB in no account, the working set 560 -> 585 MB. The
cache is bounded (1/32 of the machine's memory, 128-512 MB; least recently used images only it holds are dropped); the
idle renderers' scratch is freed after 5 s with the total over 96 MB.

### A running surface's planes (round 456, task 0432)
The planes of a 4096 x 4096 surface evaluating on its worker were **738 MB** (44 bytes a texel). The cover, metallic and
emission planes (4, 4, 12 bytes) are now made only when a layer writes or reads them: a stack without them holds **402 MB**
(24 bytes), one with a metallic layer 470 MB. The finished images skip the flat ones - Normal / Roughness / Height switched
off, Metallic / Emission unwritten - until something asks for them (a surface used for its albedo holds one image, not
six). Planes, images and mips are byte for byte what the full path makes (unit-tested on six stacks, switches on and off).

### What Pass 16 didn't measure (round 433)
- **A 30-minute soak** (`BLENDITY_FUZZ_MINUTES=30 blendity_stress --only editor_fuzz`): no crash in 194,633 frames
  after two crashes it found were fixed (a divide by zero in a scroll area, the status bar's Undo reading an empty
  stack). The working set rose once, 238 -> 1,302 MB by minute 4, then flat for 26 minutes: working memory, not a leak
  (not the scene, the undo history or the textures; its holder is open).
- **50,000 cubes:** build 61 ms, save 270 ms (19.1 MB), open 633 ms over 621 frames, undo a delete 77 ms; **delete all
  365 -> 28.6 ms** (deleting many objects was quadratic). The Scene view **100.8 ms a frame on the card**
  (gathering 23.3, the views' GPU path 32.2), 137.2 on the CPU - open, with Shinano's 3 ms (the change counter).
- **SideRail path traced** (F12, 1280 x 720, 64 samples): 90.9 s on the CPU (Embree); one 698 ms frame while it ran
  (open). The rasterized F12: 0.45 s.
- Not measurable here, with what each needs: docs/tasks/0409.

## Pass 16: the performance suite, the responsiveness budget (round 411, ADR 0105)

The suite in one command: `py tools/perf_suite.py [--quick] [--ui] [--world "<project>|<scene.unity>"] [--write docs/PERFORMANCE.md]`
runs the stress sections (`responsiveness`: every heavy operation's longest frame while it ran; `operations`: the inventory
sweep of every console verb, keymap action and window on three scenes; `world_like`: the Unity-world stand-in's frames;
and the older rows), `tools/bench_ui.py`'s window rows, and `tools/bench_world.py` on the real VRChat projects (SideRail,
Shinano - the user's, never committed), compares every row with `stress/results/baseline.md` (a regression is a cell grown
by more than 20 %, an OVER row one past the budget: 50 ms while a job runs, 100 ms for a one-frame operation) and writes
the tables below. The baseline before any fix is the first table; rounds 412-419 fix the OVER rows and the slowest of the
sweep's list.

### Pass 16 in one table (round 420, the write-up)

This machine (AMD Ryzen, RTX 4070 SUPER, Windows 11), the build with Blender's libraries. Before: round 411's suite and
`tools/bench_world.py` runs; after: the same tools on the round-419 build.

| What | Before Pass 16 | After |
|---|---|---|
| Responsiveness rows over the budget (ADR 0105) | 21 of 38 | 4 of 38: Edit Mode entry at 500k faces on the CPU (124 ms), the OBJ and USDA imports' landing frames (69 / 61 ms), a Generate Lighting frame (54 ms) |
| The inventory sweep: operations over 50 / 100 ms | 9 / 4 of 969 (round 418's first run) | 2 / 1 (`gpu list`: the card opened once; `layout 2 by 3`: six views drawn at once) |
| SideRail, Scene view (card / system ms a frame, means) | 43.6 on the card (round 414, the CPU's share of each card frame 29 ms) | 10.3 / 19.6 (round 420's run) - 7.8-9.0 in rounds 415-416's quieter runs |
| SideRail, Scene + Game view with Bloom, Vignette, Color Grading | 112 (the Game view refused) | 10.4 / 12.5 |
| SideRail, Generate Lighting: the longest frame | 128,391 ms (the whole bake in one frame) | 1,225 ms (the landing frame; the bake on a worker) |
| Save / open the 500k-face mesh | 141 / 132 ms | 27 / 33 |
| The 50k sphere's PLY import / export | 29 / 40 ms | 11 / 13 |

Unity's editor on the same assets (`tools/unity_frames.py`: Unity 2022.3.22f1 opened with a window on the project
copies, no editor preference changed, the scene's renderers framed in the Scene view, each view asked to draw again
as soon as it has drawn while its camera is nudged; 300 draws after 30 warm-up ones; the interval between two of the
view's actual draws - the editor loop's period while it draws that view). Blendity's numbers are `tools/bench_world.py`'s
means of the whole editor's frame (two views, the UI, the overlays, the present) - its run gives no percentiles:

| View | Unity: median / mean / p95 ms | Blendity: presented by the card / by the system, mean ms |
|---|---|---|
| SideRail, Scene view (the whole world in view) | 10.0 / 25.6 / 99.2 | 10.3 / 19.6 |
| SideRail, Game view (Bloom, Vignette, Color Grading) | 4.5 / 4.8 / 6.6 | 10.4 / 12.5 (with the Scene view) |
| Shinano, Scene view | 2.1 / 2.2 / 2.9 | 7.0 (round 415's build) |
| Shinano, Game view | 2.4 / 2.5 / 3.4 | 5.1 / 7.2 (with the Scene view, round 416's build) |

Read with care. Unity draws SideRail's Game view about twice as fast as Blendity and Shinano's views two to three times
as fast. SideRail's Scene view is a draw: Unity's median frame (10.0 ms) matches Blendity's mean on the card (10.3),
while its mean (25.6) and p95 (99) show long frames Blendity's run doesn't have. The framing matters: a first Unity run,
left at the last layout's close-up pivot, drew SideRail's Scene view in 1.9 ms - so these rows compare the whole world
in view on both sides. Window sizes differ (Unity's last layout against Blendity's 2560 x 1369). Blendity's views hold
60 fps on these assets when the card presents them; presented by the system SideRail's Scene view is about 51 fps.

Still open (ranked by what a user meets first):
1. **SideRail's `budget pc` (10 s) and `export unitypackage` (22 s; Shinano 11 s)** run in one call in the headless
   pipeline - the windowed editor's tray covers the export's writing (round 372) but not the budget's scan.
2. **Generate Lighting's landing frame** on SideRail (1.2 s) and on the stand-in (54 ms): the lightmaps' upload and the
   probes' publish in one frame.
3. **Shinano's first F12 (raster) frame** (393 ms): the render's snapshot of a skinned, lilToon avatar.
4. **Edit Mode entry at 500k faces with the views on the CPU** (124 ms; the card's 6 ms cage covers the default).
5. **The OBJ and USDA imports' landing frames** (61-69 ms).
6. **oneTBB's costs** (ADR 0112): Exit Edit Mode on 500k faces 3 -> 10 ms, Apply Modifiers (Subdivision) 39 -> 54 ms.
7. **The parity section's "Undo of the delete, 10,000 objects"**: 24.8 ms in Pass 15's table, 46.8 with the system
   allocator in round 419's A/B (33.9 with oneTBB's); the quick suite's undo of the same delete 27.2 -> 25.3 ms. The
   parity row's rise is unexplained and not chased this pass.

### Before Pass 16 (round 411's baseline)

<!-- pass16-table -->
Machine: Big-Brother AMD64, Windows-11-10.0.26200-SP0. Sections: Responsiveness, Operations, Unity world (stand-in), Editor frames in a working scene, Baked lighting (Generate Lighting), Texture bake (task 0036), Path tracer: BVH build and ray throughput (Blendity BVH vs Embree), Scene save / load (text format), Undo snapshots: copy-on-write vs deep copy, Live Link (task 0172): what the link costs the editor's frame.

### Responsiveness

| operation | longest frame ms | mean frame ms | total s | frames | in the tray | budget |
|---|---|---|---|---|---|---|
| F12 rasterized, 400 spheres at 1280 x 720 | 267.1 | 267.1 | 0.27 | 1 | - | OVER |
| F12 path traced on the CPU, 400 spheres, 4 samples at 640 x 360 | 196.0 | 143.7 | 0.29 | 2 | Render | OVER |
| Render Animation, 4 frames of 1,000 keyed boxes at 640 x 360 | 51.9 | 51.9 | 0.05 | 1 | Rendering animation | OVER |
| Render Camera Sequence, 4 cameras at 640 x 360 | 109.3 | 109.3 | 0.11 | 1 | - | OVER |
| Generate Lighting, 50 cubes at 4 texels/m (lightmaps, then the probes) | 16.1 | 16.1 | 0.02 | 1 | - | ok |
| Bake Mesh Maps, the 50k sphere at 512 | 3.7 | 1.2 | 0.35 | 297 | Mesh Maps | ok |
| Bake Textures, a textured part at 512 | 112.1 | 112.1 | 0.11 | 1 | - | OVER |
| A surface's first evaluation, the 50k sphere | 118.3 | 118.3 | 0.12 | 1 | - | OVER |
| Boolean difference, the 50k sphere minus a cube | 57.5 | 57.5 | 0.06 | 1 | - | ok |
| Decimate modifier on the 500k sphere (its first evaluation) | 881.6 | 881.6 | 0.88 | 1 | - | OVER |
| Subdivide, 2 levels on the 50k sphere | 178.5 | 178.5 | 0.18 | 1 | - | OVER |
| DynaMesh at 128 on the 50k sphere | 101.8 | 101.8 | 0.10 | 1 | - | OVER |
| Quad Remesh to 4,000 faces, the 50k sphere | 2.0 | 1.1 | 2.89 | 2722 | Quad Remesh | ok |
| Skin bind, automatic weights on a 50k-vertex tube | 2.6 | 1.0 | 0.14 | 131 | Skin: Automatic Weights | ok |
| Join 10,000 cubes | 42.3 | 42.3 | 0.04 | 1 | - | ok |
| Separate the joined cubes by loose parts | 1115487.9 | 1115487.9 | 1115.49 | 1 | - | OVER |
| Apply Modifiers, a Subdivision Surface on the 50k sphere | 38.6 | 38.6 | 0.04 | 1 | - | ok |
| Undo the delete of 10,000 cubes | 27.2 | 27.2 | 0.03 | 1 | - | ok |
| Enter Edit Mode on the 500k sphere | 134.8 | 134.8 | 0.13 | 1 | - | OVER |
| Save the 500k sphere's scene | 171.3 | 171.3 | 0.17 | 1 | - | OVER |
| Save the 10,000 cubes' scene | 34.9 | 34.9 | 0.03 | 1 | - | ok |
| Open the 500k sphere's scene | 202.0 | 202.0 | 0.20 | 1 | - | OVER |
| Open the 10,000 cubes' scene | 102.5 | 102.5 | 0.10 | 1 | - | OVER |
| Export the 50k sphere as obj | 122.8 | 122.8 | 0.12 | 1 | - | OVER |
| Import the 50k sphere from obj | 201.6 | 201.6 | 0.20 | 1 | - | OVER |
| Export the 50k sphere as fbx | 28.2 | 28.2 | 0.03 | 1 | - | ok |
| Import the 50k sphere from fbx | 109.2 | 109.2 | 0.11 | 1 | - | OVER |
| Export the 50k sphere as glb | 39.9 | 39.9 | 0.04 | 1 | - | ok |
| Import the 50k sphere from glb | 114.3 | 114.3 | 0.11 | 1 | - | OVER |
| Export the 50k sphere as stl | 30.4 | 30.4 | 0.03 | 1 | - | ok |
| Import the 50k sphere from stl | 81.2 | 81.2 | 0.08 | 1 | - | ok |
| Export the 50k sphere as ply | 44.0 | 44.0 | 0.04 | 1 | - | ok |
| Import the 50k sphere from ply | 77.4 | 77.4 | 0.08 | 1 | - | ok |
| Export the 50k sphere as usda | 122.9 | 122.9 | 0.12 | 1 | - | OVER |
| Import the 50k sphere from usda | 182.8 | 182.8 | 0.18 | 1 | - | OVER |
| Build the worldlike stand-in (quick: 64 textures) | 50.3 | 50.3 | 0.05 | 1 | - | ok |
| Generate Lighting on worldlike (180 parts at 2 texels/m) | 2376.7 | 2376.7 | 2.38 | 1 | - | OVER |
| F12 rasterized, worldlike at 1280 x 720 | 91.6 | 91.6 | 0.09 | 1 | - | ok |
| Puppet solve, AutoPhysics, AI inbetweening, MoonRay, Live Link with clients | - | - | - | - | not run here (downloads, rigs or clients; stress physics / livelink have their rows) | - |

### Operations

| operation | kind | scene | op ms | next frame ms | longest ms |
|---|---|---|---|---|---|
| device cpu | command | starter | 198.6 | 1.0 | 198.6 |
| Materials | window | starter | 0.0 | 102.8 | 102.8 |
| render.image | action | worldlike | 81.0 | 2.8 | 81.0 |
| render.screenshot | action | worldlike | 0.0 | 2.3 | 59.2 |
| layout 2 by 3 | command | worldlike | 0.0 | 58.1 | 58.1 |
| texture uvgrid | command | worldlike | 0.1 | 50.7 | 50.7 |
| render.screenshot | action | starter | 0.0 | 1.0 | 45.7 |
| render.image | action | starter | 44.9 | 1.3 | 44.9 |
| Game | window | worldlike | 0.0 | 42.9 | 42.9 |
| droponsurface 450 300 | command | worldlike | 0.3 | 41.9 | 41.9 |
| play | command | worldlike | 0.7 | 41.5 | 41.5 |
| view.side | action | worldlike | 0.0 | 25.6 | 38.2 |
| object.drop_to_floor | action | worldlike | 0.1 | 36.5 | 36.5 |
| scale 2 | command | worldlike | 0.1 | 36.4 | 36.4 |
| position 0 1 0 | command | worldlike | 0.1 | 36.2 | 36.2 |
| object.move_to_view | action | worldlike | 0.1 | 35.8 | 35.8 |
| rotate 0 90 0 | command | worldlike | 0.1 | 35.7 | 35.7 |
| palette run create cube | command | worldlike | 3.1 | 35.5 | 35.5 |
| subdivide 3 | command | worldlike | 0.5 | 34.7 | 34.7 |
| newslotmat 1 | command | worldlike | 4.3 | 33.9 | 33.9 |
| view.frame | action | worldlike | 0.0 | 27.4 | 33.9 |
| create Cube | command | worldlike | 0.1 | 33.8 | 33.8 |
| mesh.merge_center | action | worldlike | 0.1 | 33.2 | 33.2 |
| duplicate | command | worldlike | 0.2 | 33.1 | 33.1 |
| sculpt on | command | worldlike | 0.8 | 33.0 | 33.0 |
| hair rig | command | worldlike | 0.2 | 32.9 | 32.9 |
| delete | command | worldlike | 0.0 | 32.8 | 32.8 |
| edit.duplicate | action | worldlike | 0.1 | 32.8 | 32.8 |
| uvxf fit | command | worldlike | 0.0 | 32.7 | 32.7 |
| origin bounds | command | worldlike | 0.2 | 32.6 | 32.6 |
| mesh.recalc_normals | action | worldlike | 0.1 | 32.5 | 32.5 |
| uv pack | command | worldlike | 0.1 | 32.4 | 32.4 |
| mesh.connect | action | worldlike | 0.1 | 32.4 | 32.4 |
| vgroup add A | command | worldlike | 0.2 | 32.4 | 32.4 |
| mesh.dissolve | action | worldlike | 0.1 | 32.2 | 32.2 |
| mesh.merge_distance | action | worldlike | 0.2 | 32.1 | 32.1 |
| edit.delete | action | worldlike | 0.0 | 32.0 | 32.0 |
| seam 0 1 | command | worldlike | 0.1 | 31.9 | 31.9 |
| smooth | command | worldlike | 0.2 | 31.9 | 31.9 |
| quickmenu pick Delete | command | worldlike | 2.8 | 31.9 | 31.9 |

### Unity world (stand-in)

| row | frame ms (mean) | longest ms | hashing ms | gathering ms | gpu path ms | views |
|---|---|---|---|---|---|---|
| Scene view, views on the CPU | 25.4 | 29.1 | 0.11 | 0.19 | 0.00 | CPU (Viewport Device) |
| Scene view, views on the card (or the CPU when refused) | 25.4 | 27.7 | 0.10 | 0.23 | 0.00 | GPU: NVIDIA GeForce RTX 4070 SUPER (a view on the CPU: a see-through toon material) |
| Scene + Game view (the camera's Bloom, Vignette, Grading), views on the CPU | 36.6 | 40.4 | 0.14 | 0.28 | 0.00 | CPU (Viewport Device) |
| Scene + Game view, views on the card | 36.3 | 38.1 | 0.13 | 0.24 | 0.00 | GPU: NVIDIA GeForce RTX 4070 SUPER (a view on the CPU: a see-through toon material) |

### Editor frames in a working scene

| frame | ms / frame | shadow renders / frame | view renders / frame | Scene view 3D ms | of it overlays ms | Game view ms | shadow map ms | Camera Preview ms | UI and the rest ms |
|---|---|---|---|---|---|---|---|---|---|
| idle (nothing changed) | 1.73 | 0.00 | 0.00 | 0.09 | 0.00 | 0.08 | 0.00 | 0.03 | 1.53 |
| mouse moving over the Hierarchy | 1.74 | 0.00 | 0.00 | 0.09 | 0.00 | 0.08 | 0.00 | 0.03 | 1.54 |
| orbiting the Scene view | 8.18 | 0.00 | 1.00 | 6.18 | 0.84 | 0.10 | 0.00 | 0.04 | 1.83 |
| moving an object | 17.35 | 1.00 | 3.00 | 8.88 | 0.84 | 5.05 | 2.33 | 1.57 | 1.85 |
| moving an object, the views on the GPU (task 0096) | 4.58 | 0.00 | 3.00 | 1.48 | 0.09 | 0.91 | 0.00 | 0.90 | 1.30 |
| dragging a static object, Realtime GI, automatic | 80.68 | 1.00 | 3.00 | 29.32 | 0.89 | 6.34 | 1.83 | 20.50 | 24.51 |
| dragging a static object, Realtime GI, manual | 19.42 | 1.00 | 3.00 | 9.60 | 0.84 | 6.09 | 1.93 | 1.75 | 1.98 |
| dragging a static object, Manual + Preview Lighting (waits for the drag to stop) | 19.71 | 1.00 | 3.00 | 9.76 | 0.90 | 6.20 | 2.09 | 1.68 | 2.06 |
| editing a material colour | 15.16 | 0.00 | 3.00 | 6.59 | 0.83 | 5.23 | 0.00 | 1.52 | 1.82 |
| Edit Mode: a 50k-face mesh changes every frame (not a drag: the overlap check runs too) | 46.05 | 1.00 | 2.00 | 23.01 | 8.71 | 11.07 | 4.11 | 0.00 | 5.06 |
| Edit Mode: dragging a vertex of the 50k-face mesh with the Move gizmo | 24.12 | 1.00 | 1.00 | 16.84 | 6.32 | 0.19 | 3.00 | 0.00 | 7.09 |
| Edit Mode: G (moving a vertex of the 50k-face mesh with the mouse) | 24.66 | 1.00 | 1.00 | 17.11 | 6.13 | 0.17 | 3.09 | 0.00 | 7.37 |
| Edit Mode: the same Move gizmo drag, the views on the GPU (task 0096) | 9.74 | 0.00 | 1.00 | 4.21 | 0.18 | 0.12 | 0.00 | 0.00 | 5.40 |
| playing | 12.98 | 0.00 | 2.00 | 6.45 | 1.05 | 4.92 | 0.00 | 0.00 | 1.61 |
| playing, the views on the GPU (task 0096) | 5.45 | 0.00 | 2.00 | 2.82 | 0.08 | 1.65 | 0.00 | 0.00 | 0.97 |
| moving an object, a textured scene with a Sky world, the views on the GPU (task 0098) | 7.26 | 0.00 | 3.00 | 3.06 | 0.10 | 1.47 | 0.00 | 1.42 | 1.30 |
| moving an object, the textured scene with a Gradient world, the views on the GPU (task 0101) | 10.47 | 0.00 | 3.00 | 3.83 | 0.18 | 3.32 | 0.00 | 1.50 | 1.81 |
| moving an object, the textured scene with a Gradient world, the views on the CPU | 19.19 | 1.00 | 3.00 | 8.79 | 1.08 | 6.89 | 1.88 | 1.65 | 1.85 |
| moving an object, glass, transparent and axis materials, shaded shading, the views on the GPU (task 0195) | 24.47 | 0.00 | 3.00 | 8.47 | 0.09 | 7.21 | 0.00 | 7.08 | 1.70 |
| moving an object, glass, transparent and axis materials, shaded shading, the views on the CPU (task 0195) | 35.87 | 1.00 | 3.00 | 14.95 | 1.03 | 14.19 | 1.79 | 4.95 | 1.78 |
| moving an object, glass, transparent and axis materials, solid shading, the views on the GPU (task 0195) | 23.48 | 0.00 | 3.00 | 8.40 | 0.09 | 7.15 | 0.00 | 6.37 | 1.55 |
| moving an object, glass, transparent and axis materials, solid shading, the views on the CPU (task 0195) | 31.65 | 1.00 | 3.00 | 8.92 | 0.99 | 14.04 | 1.91 | 6.88 | 1.81 |
| moving an object, toon materials with painted maps, the views on the GPU (task 0196) | 9.87 | 0.00 | 3.00 | 3.54 | 0.09 | 2.95 | 0.00 | 1.93 | 1.45 |
| moving an object, toon materials with painted maps, the views on the CPU (task 0196) | 27.13 | 1.00 | 3.00 | 10.74 | 1.14 | 12.26 | 2.04 | 2.13 | 2.00 |
| moving an object, camera filters on the Main Camera, the views on the GPU (task 0197) | 38.72 | 0.00 | 3.00 | 4.12 | 0.10 | 23.02 | 0.00 | 9.55 | 2.02 |
| moving an object, camera filters on the Main Camera, the views on the CPU (task 0197) | 45.42 | 1.00 | 3.00 | 10.80 | 1.05 | 24.00 | 2.08 | 8.54 | 2.07 |

### Baked lighting (Generate Lighting)

| static objects | texels | lightmaps | bake s | texels/s | Mrays/s | filter + dilate ms |
|---|---|---|---|---|---|---|
| 10 | 12371 | 1 | 0.02 | 550465.7 | 47.18 | 4.07 |
| 100 | 122375 | 1 | 0.26 | 467097.4 | 46.88 | 61.84 |

### Texture bake (task 0036)

| faces | size | threads | ms | texels covered | problems |
|---|---|---|---|---|---|
| 2048 | 512 | 32 | 23.2 | 103222 | 0 |
| 51200 | 2048 | 8 | 671.1 | 1528414 | 0 |

### Path tracer: BVH build and ray throughput (Blendity BVH vs Embree)

| objects | triangles | BVH build ms | Embree build ms | BVH Mrays/s | Embree Mrays/s | Embree speed-up |
|---|---|---|---|---|---|---|
| 16 | 20.5k | 1.3 | 0.9 | 44.6 | 80.7 | 1.81x |
| 256 | 327.7k | 1.6 | 0.8 | 27.0 | 59.8 | 2.22x |
| unique meshes | triangles | backend | first build ms | move 1 object ms | edit 1 mesh ms | rebuilt |
| 64 | 81.9k | Blendity BVH | 6.8 | 0.7 | 1.7 | 1 |
| 64 | 81.9k | Embree | 4.2 | 0.7 | 1.0 | 1 |
| samples | unguided RMSE | guided RMSE | unguided ms | guided ms | efficiency gain |
| 256 | 0.0103 | 0.0133 | 681.6 | 1201.7 | 0.34x |
| 512 | 0.0061 | 0.0109 | 1363.1 | 2346.1 | 0.18x |
| 256, BSDF-only vs mesh-light NEE | 0.0528 | 0.0103 | 477.3 | 683.8 | 18.48x |
| resolution | A-Trous ms | OpenImageDenoise ms | OpenImageDenoise on the GPU ms |
| 640x360 | 31.1 | 52.6 | 4.9 |
| 1280x720 | 115.1 | 210.7 | 20.1 |

### Scene save / load (text format)

| case | file size | save ms | load ms | load MB/s |
|---|---|---|---|---|
| 1000 objects (shared cube) | 364.1 KB | 21.4 | 6.6 | 56.2 |
| 1 mesh, 24.6k verts | 3.2 MB | 10.9 | 5.6 | 603.8 |
| GLB export (task 0178) | objects | triangles | file size | ms |
| 256 icospheres | 256 | 327.7k | 10.8 MB | 166.7 |

### Undo snapshots: copy-on-write vs deep copy

| objects | total verts | CoW clone ms | deep copy ms | deep copy memory |
|---|---|---|---|---|
| 10 | 61.5k | 0.04 | 1.1 | 3.8 MB |
| 100 | 614.6k | 0.11 | 11.2 | 37.7 MB |

### Live Link (task 0172): what the link costs the editor's frame

| case | frame ms (mean / most) | comparing the scene ms (mean / most) | messages | MB sent | note |
|---|---|---|---|---|---|
| link off | 12.84 / 13.56 | - | - | - |  |
| link on, no client | 12.74 / 13.62 | - | 0 | 0 | nothing is compared without a client |
| 1 client | 13.95 / 16.96 | 1.83 / 2.87 | 21084 | 1.92 | 0 replaced before sending |
| 2 clients | 14.31 / 18.93 | 2.00 / 3.51 | 42168 | 3.84 | 0 replaced before sending |
| a client's sync with a 95232-face mesh | most 14.32 | - | - | 7.95 | the worker built 1005 glTF binaries in 130 ms; the sync took 948 ms of frames |
| a vertex of the 95232-face mesh moved every frame | 17.23 | 1.81 / 3.51 | 35 deforms | 37.06 | 95234 vertices: 1.09 MB a deform |
| a client leaves mid-send | most 3.33 over the next 30 frames | - | - | - | 0 client(s) left connected |

<!-- /pass16-table -->

### After Pass 16 (round 420: `tools/perf_suite.py --quick` on the round-419 build; also `stress/results/baseline.md`)

<!-- pass16-after-table -->
Machine: Big-Brother AMD64, Windows-11-10.0.26200-SP0. Sections: Responsiveness, Operations, Unity world (stand-in), Editor frames in a working scene, Baked lighting (Generate Lighting), Texture bake (task 0036), Path tracer: BVH build and ray throughput (Blendity BVH vs Embree), Scene save / load (text format), Undo snapshots: copy-on-write vs deep copy, Live Link (task 0172): what the link costs the editor's frame.

### Responsiveness

| operation | longest frame ms | mean frame ms | total s | frames | in the tray | budget |
|---|---|---|---|---|---|---|
| F12 rasterized, 400 spheres at 1280 x 720 | 4.2 | 1.8 | 0.07 | 40 | Render | ok |
| F12 path traced on the CPU, 400 spheres, 4 samples at 640 x 360 | 2.1 | 1.5 | 0.31 | 200 | Render | ok |
| Render Animation, 4 frames of 1,000 keyed boxes at 640 x 360 | 13.5 | 5.8 | 0.02 | 3 | Rendering animation | ok |
| Render Camera Sequence, 4 cameras at 640 x 360 | 16.5 | 3.4 | 0.10 | 31 | Rendering camera sequence | ok |
| Generate Lighting, 50 cubes at 4 texels/m (lightmaps, then the probes) | 5.5 | 2.0 | 0.02 | 9 | Baking lighting | ok |
| Bake Mesh Maps, the 50k sphere at 512 | 2.9 | 1.1 | 0.33 | 292 | Mesh Maps | ok |
| Bake Textures, a textured part at 512 | 4.5 | 2.0 | 0.07 | 34 | Bake Textures | ok |
| A surface's first evaluation, the 50k sphere | 38.7 | 1.6 | 0.16 | 103 | Surface | ok |
| Boolean difference, the 50k sphere minus a cube | 48.8 | 48.8 | 0.05 | 1 | - | ok |
| Decimate modifier on the 500k sphere (its first evaluation) | 8.4 | 1.1 | 1.16 | 1038 | Evaluating Parity Sphere | ok |
| Subdivide, 2 levels on the 50k sphere | 3.4 | 1.2 | 0.05 | 45 | Subdivide x2 | ok |
| DynaMesh at 128 on the 50k sphere | 2.6 | 1.1 | 0.11 | 107 | DynaMesh 128 | ok |
| Quad Remesh to 4,000 faces, the 50k sphere | 2.6 | 1.0 | 2.47 | 2476 | Quad Remesh | ok |
| Skin bind, automatic weights on a 50k-vertex tube | 2.8 | 1.0 | 0.11 | 109 | Skin: Automatic Weights | ok |
| Join 10,000 cubes | 47.6 | 47.6 | 0.05 | 1 | - | ok |
| Separate the joined cubes by loose parts | 84.8 | 84.8 | 0.08 | 1 | - | ok |
| Apply Modifiers, a Subdivision Surface on the 50k sphere | 54.4 | 54.4 | 0.05 | 1 | - | ok |
| Undo the delete of 10,000 cubes | 25.3 | 25.3 | 0.03 | 1 | - | ok |
| Enter Edit Mode on the 500k sphere | 124.5 | 124.5 | 0.12 | 1 | Overlap check | OVER |
| Save the 500k sphere's scene | 2.9 | 1.2 | 0.04 | 31 | Saving big.scene | ok |
| Save the 10,000 cubes' scene | 25.2 | 9.9 | 0.04 | 4 | Saving cubes.scene | ok |
| Open the 500k sphere's scene | 1.5 | 0.8 | 0.04 | 57 | Opening big.scene | ok |
| Open the 10,000 cubes' scene | 14.0 | 0.9 | 0.12 | 139 | Opening cubes.scene | ok |
| Export the 50k sphere as obj | 4.0 | 1.2 | 0.05 | 45 | Writing sphere50k.obj | ok |
| Import the 50k sphere from obj | 69.3 | 1.4 | 0.16 | 113 | Reading sphere50k.obj | OVER |
| Export the 50k sphere as fbx | 3.5 | 1.2 | 0.03 | 28 | Writing sphere50k.fbx | ok |
| Import the 50k sphere from fbx | 45.1 | 1.3 | 0.12 | 91 | Reading sphere50k.fbx | ok |
| Export the 50k sphere as glb | 4.4 | 1.2 | 0.05 | 45 | Writing sphere50k.glb | ok |
| Import the 50k sphere from glb | 22.8 | 1.0 | 0.11 | 117 | Reading sphere50k.glb | ok |
| Export the 50k sphere as stl | 3.4 | 1.3 | 0.02 | 14 | Writing sphere50k.stl | ok |
| Import the 50k sphere from stl | 35.5 | 1.1 | 0.11 | 97 | Reading sphere50k.stl | ok |
| Export the 50k sphere as ply | 3.9 | 1.2 | 0.02 | 18 | Writing sphere50k.ply | ok |
| Import the 50k sphere from ply | 22.4 | 1.0 | 0.09 | 82 | Reading sphere50k.ply | ok |
| Export the 50k sphere as usda | 4.2 | 1.1 | 0.17 | 154 | Writing sphere50k.usda | ok |
| Import the 50k sphere from usda | 60.5 | 1.1 | 0.21 | 181 | Reading sphere50k.usda | OVER |
| Build the worldlike stand-in (quick: 64 textures) | 49.7 | 49.7 | 0.05 | 1 | - | ok |
| Generate Lighting on worldlike (180 parts at 2 texels/m) | 54.3 | 1.5 | 2.84 | 1855 | Baking lighting | OVER |
| F12 rasterized, worldlike at 1280 x 720 | 3.4 | 2.1 | 0.10 | 49 | Render | ok |
| Puppet solve, AutoPhysics, AI inbetweening, MoonRay, Live Link with clients | - | - | - | - | not run here (downloads, rigs or clients; stress physics / livelink have their rows) | - |

### Operations

| operation | kind | scene | op ms | next frame ms | longest ms |
|---|---|---|---|---|---|
| gpu list | command | starter | 204.4 | 0.9 | 204.4 |
| texture uvgrid | command | worldlike | 0.1 | 61.3 | 61.3 |
| layout 2 by 3 | command | worldlike | 0.0 | 56.0 | 56.0 |
| droponsurface 450 300 | command | worldlike | 0.2 | 39.8 | 39.8 |
| play | command | worldlike | 0.9 | 39.7 | 39.7 |
| Game | window | worldlike | 0.0 | 38.4 | 38.4 |
| Materials | window | worldlike | 0.0 | 36.7 | 36.7 |
| Materials | window | starter | 0.0 | 36.5 | 36.5 |
| position 0 1 0 | command | worldlike | 0.1 | 35.1 | 35.1 |
| object.move_to_view | action | worldlike | 0.1 | 34.9 | 34.9 |
| object.drop_to_floor | action | worldlike | 0.1 | 34.9 | 34.9 |
| rotate 0 90 0 | command | worldlike | 0.1 | 34.4 | 34.4 |
| view.side | action | worldlike | 0.0 | 22.8 | 33.9 |
| scale 2 | command | worldlike | 0.1 | 32.4 | 32.4 |
| newslotmat 1 | command | worldlike | 6.6 | 31.8 | 31.8 |
| edit.duplicate | action | worldlike | 0.2 | 31.2 | 31.2 |
| smooth | command | worldlike | 0.2 | 31.1 | 31.1 |
| delete | command | worldlike | 0.0 | 31.0 | 31.0 |
| meshop triangulate | command | worldlike | 0.2 | 30.9 | 30.9 |
| duplicate | command | worldlike | 0.2 | 30.8 | 30.8 |
| origin bounds | command | worldlike | 0.1 | 30.7 | 30.7 |
| create Cube | command | worldlike | 0.1 | 30.7 | 30.7 |
| wpnormalize | command | worldlike | 0.0 | 30.4 | 30.4 |
| hair rig | command | worldlike | 0.2 | 30.3 | 30.3 |
| palette run create cube | command | worldlike | 3.8 | 30.2 | 30.2 |
| seam 0 1 | command | worldlike | 0.2 | 30.1 | 30.1 |
| mesh.dissolve | action | worldlike | 0.1 | 30.1 | 30.1 |
| uv pack | command | worldlike | 0.1 | 30.0 | 30.0 |
| quickmenu pick Delete | command | worldlike | 2.6 | 30.0 | 30.0 |
| wpclean 0.6 | command | worldlike | 0.0 | 29.9 | 29.9 |
| subdivide 3 | command | worldlike | 0.2 | 2.6 | 29.7 |
| mesh.recalc_normals | action | worldlike | 0.2 | 29.6 | 29.6 |
| vgroup add A | command | worldlike | 0.1 | 29.4 | 29.4 |
| edit.delete | action | worldlike | 0.0 | 29.2 | 29.2 |
| mesh.extrude | action | worldlike | 0.1 | 29.0 | 29.0 |
| mesh.merge_distance | action | worldlike | 0.2 | 28.9 | 28.9 |
| world sky | command | worldlike | 0.1 | 28.8 | 28.8 |
| sculpt on | command | worldlike | 1.1 | 28.1 | 28.1 |
| mesh.fill | action | worldlike | 0.1 | 28.0 | 28.0 |
| mode.sculpt_toggle | action | worldlike | 1.0 | 27.9 | 27.9 |

### Unity world (stand-in)

| row | frame ms (mean) | longest ms | hashing ms | gathering ms | gpu path ms | views |
|---|---|---|---|---|---|---|
| Scene view, views on the CPU | 22.7 | 25.1 | 0.08 | 0.21 | 0.00 | CPU (Viewport Device) |
| Scene view, views on the card (or the CPU when refused) | 5.4 | 6.5 | 0.07 | 0.19 | 3.40 | GPU: NVIDIA GeForce RTX 4070 SUPER (approximated: a see-through toon material without its band edges and painted maps; Subsurface, Sheen and Coat approximated, Anisotropic ignored) |
| Scene + Game view (the camera's Bloom, Vignette, Grading), views on the CPU | 36.5 | 37.8 | 0.11 | 0.28 | 0.00 | CPU (Viewport Device) |
| Scene + Game view, views on the card | 8.6 | 9.6 | 0.13 | 0.27 | 6.70 | GPU: NVIDIA GeForce RTX 4070 SUPER (approximated: a see-through toon material without its band edges and painted maps; Subsurface, Sheen and Coat approximated, Anisotropic ignored) |

### Editor frames in a working scene

| frame | ms / frame | shadow renders / frame | view renders / frame | Scene view 3D ms | of it overlays ms | Game view ms | shadow map ms | Camera Preview ms | UI and the rest ms |
|---|---|---|---|---|---|---|---|---|---|
| idle (nothing changed) | 1.77 | 0.00 | 0.00 | 0.09 | 0.00 | 0.08 | 0.00 | 0.03 | 1.58 |
| mouse moving over the Hierarchy | 1.75 | 0.00 | 0.00 | 0.09 | 0.00 | 0.07 | 0.00 | 0.03 | 1.56 |
| orbiting the Scene view | 8.21 | 0.00 | 1.00 | 6.38 | 0.83 | 0.10 | 0.00 | 0.03 | 1.68 |
| moving an object | 17.03 | 1.00 | 3.00 | 8.52 | 0.82 | 5.07 | 2.27 | 1.60 | 1.83 |
| moving an object, the views on the GPU (task 0096) | 5.27 | 0.00 | 3.00 | 1.81 | 0.11 | 1.05 | 0.00 | 1.02 | 1.39 |
| dragging a static object, Realtime GI, automatic | 71.18 | 1.00 | 3.00 | 26.33 | 0.80 | 6.34 | 1.68 | 18.27 | 20.24 |
| dragging a static object, Realtime GI, manual | 19.69 | 1.00 | 3.00 | 9.61 | 0.84 | 6.47 | 1.86 | 1.78 | 1.83 |
| dragging a static object, Manual + Preview Lighting (waits for the drag to stop) | 19.97 | 1.00 | 3.00 | 9.64 | 0.90 | 6.52 | 1.88 | 1.78 | 2.03 |
| editing a material colour | 14.89 | 0.00 | 3.00 | 6.48 | 0.84 | 5.04 | 0.00 | 1.65 | 1.72 |
| Edit Mode: a 50k-face mesh changes every frame (not a drag: the overlap check runs too) | 38.07 | 1.00 | 2.00 | 21.84 | 8.09 | 9.83 | 3.90 | 0.00 | 2.87 |
| Edit Mode: dragging a vertex of the 50k-face mesh with the Move gizmo | 23.43 | 1.00 | 1.00 | 15.63 | 5.35 | 0.17 | 2.94 | 0.00 | 7.62 |
| Edit Mode: G (moving a vertex of the 50k-face mesh with the mouse) | 23.24 | 1.00 | 1.00 | 16.40 | 5.58 | 0.16 | 2.94 | 0.00 | 6.66 |
| Edit Mode: the same Move gizmo drag, the views on the GPU (task 0096) | 7.67 | 0.00 | 1.00 | 2.91 | 0.13 | 0.10 | 0.00 | 0.00 | 4.66 |
| playing | 13.42 | 0.00 | 2.00 | 6.74 | 1.04 | 5.02 | 0.00 | 0.00 | 1.65 |
| playing, the views on the GPU (task 0096) | 6.26 | 0.00 | 2.00 | 2.90 | 0.10 | 2.11 | 0.00 | 0.00 | 1.25 |
| moving an object, a textured scene with a Sky world, the views on the GPU (task 0098) | 8.85 | 0.00 | 3.00 | 3.17 | 0.11 | 2.72 | 0.00 | 1.71 | 1.24 |
| moving an object, the textured scene with a Gradient world, the views on the GPU (task 0101) | 8.10 | 0.00 | 3.00 | 2.99 | 0.11 | 2.23 | 0.00 | 1.61 | 1.27 |
| moving an object, the textured scene with a Gradient world, the views on the CPU | 19.26 | 1.00 | 3.00 | 8.77 | 1.02 | 6.96 | 1.85 | 1.72 | 1.82 |
| moving an object, glass, transparent and axis materials, shaded shading, the views on the GPU (task 0195) | 17.56 | 0.00 | 3.00 | 6.42 | 0.12 | 5.01 | 0.00 | 4.38 | 1.75 |
| moving an object, glass, transparent and axis materials, shaded shading, the views on the CPU (task 0195) | 35.49 | 1.00 | 3.00 | 14.82 | 1.01 | 14.17 | 1.83 | 4.75 | 1.74 |
| moving an object, glass, transparent and axis materials, solid shading, the views on the GPU (task 0195) | 16.54 | 0.00 | 3.00 | 5.79 | 0.12 | 4.92 | 0.00 | 4.47 | 1.36 |
| moving an object, glass, transparent and axis materials, solid shading, the views on the CPU (task 0195) | 31.23 | 1.00 | 3.00 | 8.73 | 0.99 | 14.19 | 1.85 | 6.57 | 1.74 |
| moving an object, toon materials with painted maps, the views on the GPU (task 0196) | 10.98 | 0.00 | 3.00 | 4.23 | 0.11 | 3.34 | 0.00 | 2.08 | 1.33 |
| moving an object, toon materials with painted maps, the views on the CPU (task 0196) | 26.73 | 1.00 | 3.00 | 10.26 | 1.04 | 12.43 | 1.85 | 2.28 | 1.77 |
| moving an object, camera filters on the Main Camera, the views on the GPU (task 0197) | 40.70 | 0.00 | 3.00 | 5.01 | 0.11 | 23.77 | 0.00 | 9.96 | 1.94 |
| moving an object, camera filters on the Main Camera, the views on the CPU (task 0197) | 45.94 | 1.00 | 3.00 | 10.25 | 1.03 | 25.41 | 1.75 | 8.32 | 1.95 |

### Baked lighting (Generate Lighting)

| static objects | texels | lightmaps | bake s | texels/s | Mrays/s | filter + dilate ms |
|---|---|---|---|---|---|---|
| 10 | 12371 | 1 | 0.02 | 569745.6 | 48.83 | 3.42 |
| 100 | 122375 | 1 | 0.24 | 518710.9 | 52.06 | 40.18 |

### Texture bake (task 0036)

| faces | size | threads | ms | texels covered | problems |
|---|---|---|---|---|---|
| 2048 | 512 | 32 | 22.7 | 103222 | 0 |
| 51200 | 2048 | 8 | 674.1 | 1528414 | 0 |

### Path tracer: BVH build and ray throughput (Blendity BVH vs Embree)

| objects | triangles | BVH build ms | Embree build ms | BVH Mrays/s | Embree Mrays/s | Embree speed-up |
|---|---|---|---|---|---|---|
| 16 | 20.5k | 1.1 | 0.8 | 44.0 | 81.2 | 1.85x |
| 256 | 327.7k | 2.0 | 0.9 | 26.3 | 59.1 | 2.24x |
| unique meshes | triangles | backend | first build ms | move 1 object ms | edit 1 mesh ms | rebuilt |
| 64 | 81.9k | Blendity BVH | 6.8 | 0.7 | 1.7 | 1 |
| 64 | 81.9k | Embree | 2.7 | 0.7 | 1.0 | 1 |
| samples | unguided RMSE | guided RMSE | unguided ms | guided ms | efficiency gain |
| 256 | 0.0103 | 0.0135 | 709.2 | 1238.3 | 0.33x |
| 512 | 0.0061 | 0.0105 | 1407.4 | 2337.5 | 0.20x |
| 256, BSDF-only vs mesh-light NEE | 0.0528 | 0.0103 | 475.9 | 705.7 | 17.85x |
| resolution | A-Trous ms | OpenImageDenoise ms | OpenImageDenoise on the GPU ms |
| 640x360 | 31.8 | 50.1 | 3.8 |
| 1280x720 | 111.0 | 201.3 | 14.8 |

### Scene save / load (text format)

| case | file size | save ms | load ms | load MB/s |
|---|---|---|---|---|
| 1000 objects (shared cube) | 364.1 KB | 24.4 | 5.4 | 69.3 |
| 1 mesh, 24.6k verts | 1.5 MB | 0.5 | 0.3 | 5507.3 |
| GLB export (task 0178) | objects | triangles | file size | ms |
| 256 icospheres | 256 | 327.7k | 10.8 MB | 113.1 |

### Undo snapshots: copy-on-write vs deep copy

| objects | total verts | CoW clone ms | deep copy ms | deep copy memory |
|---|---|---|---|---|
| 10 | 61.5k | 0.03 | 0.9 | 3.8 MB |
| 100 | 614.6k | 0.11 | 11.6 | 37.7 MB |

### Live Link (task 0172): what the link costs the editor's frame

| case | frame ms (mean / most) | comparing the scene ms (mean / most) | messages | MB sent | note |
|---|---|---|---|---|---|
| link off | 12.43 / 13.26 | - | - | - |  |
| link on, no client | 12.30 / 13.40 | - | 0 | 0 | nothing is compared without a client |
| 1 client | 13.40 / 17.37 | 1.54 / 2.12 | 20102 | 1.83 | 0 replaced before sending |
| 2 clients | 13.49 / 15.04 | 1.58 / 2.71 | 40160 | 3.66 | 0 replaced before sending |
| a client's sync with a 95232-face mesh | most 11.47 | - | - | 7.95 | the worker built 1005 glTF binaries in 128 ms; the sync took 898 ms of frames |
| a vertex of the 95232-face mesh moved every frame | 16.22 | 1.60 / 2.71 | 27 deforms | 29.43 | 95234 vertices: 1.09 MB a deform |
| a client leaves mid-send | most 2.58 over the next 30 frames | - | - | - | 0 client(s) left connected |
<!-- /pass16-after-table -->


### After round 419 (the allocator, ADR 0112; `blendity_stress --only parity`, `--only world_like --quick`, A/B builds)

The build with Blender's libraries with the system allocator, oneTBB's `tbbmalloc_proxy` and mimalloc 2.1.7, each run
twice in one session (the mean): the parity section's wall time 54.8 s -> 19.1 / 19.0; over 59 timed rows oneTBB's
geometric mean 1.15x, mimalloc's 1.21x. oneTBB's is the default; mimalloc is not used (its new / delete override
crashed against Blender's DLLs - ADR 0112). Headline rows:

| Row | System | oneTBB | mimalloc |
|---|---|---|---|
| Select linked from one face, 500k faces | 122.7 ms | 83.6 | 65.6 |
| Undo of the delete, 10,000 objects | 46.8 | 33.9 | 26.4 |
| Duplicate 10,000 objects | 144.7 | 107.6 | 87.8 |
| Export the 50k sphere as FBX | 29.1 | 21.0 | 17.0 |
| Modifier: Bevel on the 50k sphere | 681.1 | 562.8 | 433.0 |
| Open a scene of 10,000 cubes | 76.5 | 61.6 | 50.5 |
| Exit Edit Mode, 500k faces | 3.2 | 9.6 | 2.8 |
| Memory: a 500k-face mesh (MB) | 150.1 | 168.6 | 201.5 |

### After round 418 (the sweep's list, task 0394; `blendity_stress --only operations`, `--only responsiveness`)

The inventory sweep (every console verb, keymap action and window on the starter scene, the worldlike stand-in and
10,000 cubes; the longest of the frames around each) before and after:

| Operation | Scene | Before: longest frame ms | After |
|---|---|---|---|
| Materials | starter | 525.0 | 39.1 |
| Materials | worldlike | 35.6 | 41.1 |
| Materials | cubes10k | 38.2 | 14.4 |
| device cpu | starter | 192.9 | 0.8 |
| Modeling Tools | cubes10k | 156.1 | 7.5 |
| deletemat Orange | starter | 121.5 | 3.7 |
| render.image | worldlike | 91.5 | 4.1 |
| render.image | cubes10k | 60.0 | 18.7 |
| render.screenshot | worldlike | 55.0 | 4.0 |
| render.screenshot | cubes10k | 52.4 | 6.9 |
| layout 2 by 3 | worldlike | 56.1 | 54.2 |
| gpu list | starter | 19.4 | 212.7 |

Over 50 / 100 ms: 9 / 4 before, 2 / 1 after (969 operations). The responsiveness rows: Separate 10,000 loose parts 107-118 -> 102.2 ms; Enter Edit Mode on the 500k sphere 124.3 ms (still over: round 417's finding).

### After round 417 (throughput the suite ranked, ADR 0111; `blendity_stress --only parity`, `--only responsiveness`)

A big mesh in the scene file is one binary chunk inside the text; the PLY, OBJ and STL writers and the PLY and OBJ
readers run on every core without per-element allocation; the Edit Mode cage on the CPU is recorded, sorted and drawn
on every core. The parity rows (this machine; Blender's from the Pass 15 table):

| Row | Round 416 | Now | Blender 5.2 (Pass 15) | Now against Blender |
|---|---|---|---|---|
| Save a scene: a 500k-face mesh | 122.7 ms (76.2 MB) | 26.5 ms (30.6 MB) | 21.6 ms (48.6 MB written) | 1.2x behind |
| Open it: a 500k-face mesh | 134.0 ms | 33.3 ms | 26.7 ms | 1.2x behind |
| Export the 50k sphere as OBJ | 120.8 ms (16.2 MB) | 33.8 ms (8.2 MB) | 44.7 ms (7.4 MB) | 1.3x ahead |
| Import the 50k sphere from OBJ | 44.7 ms | 24.5 ms | 36.7 ms | 1.5x ahead |
| Export the 50k sphere as STL | 26.7 ms (4.8 MB) | 11.7 ms (4.8 MB) | 12.4 ms (5.0 MB) | 1.1x ahead |
| Import the 50k sphere from STL | 25.5 ms | 15.9 ms | 20.5 ms | 1.3x ahead |
| Export the 50k sphere as PLY | 39.8 ms (3.0 MB) | 12.8 ms (3.0 MB) | 7.2 ms (1.9 MB) | 1.8x behind |
| Import the 50k sphere from PLY | 28.7 ms | 10.9 ms | 6.0 ms | 1.8x behind |
| Enter Edit Mode (500k faces), caches cold | 100.4 ms | 102.7 ms | 182.0 ms | 1.8x ahead |
| Select all (500k faces) | 27.9 ms | 30.9 ms | 23.1 ms | 1.3x behind |
| The responsiveness row: Enter Edit Mode on the 500k sphere, the longest frame | 132-158 ms (OVER) | 116.7 ms | - | ADR 0105's one-frame limit is 100 |

### After round 416 (the filters and lilToon on the card, ADR 0110; `tools/bench_world.py`, `blendity_stress --only world_like --quick`)

The camera's Bloom, Vignette, Color Grading, Chromatic Aberration and Film Grain run on the card over its picture when
the stack holds only those: the Game view's picture is no longer read back for the CPU's passes, and the card presents
it. lilToon shades on the card by its own model (within 0.2 / 255 of the CPU).

| Row | Round 415 | Now |
|---|---|---|
| SideRail, Scene + Game view (card / system ms) | 34.3 / 36.5 (the filters on the CPU) | 7.8 / 10.4 |
| Shinano, Scene + Game view | 5.2 / 7.8 | 5.1 / 7.2 |
| Stand-in, Scene + Game view on the card (frame / GPU path ms) | 23.9 / 10.3 | 7.9 / 6.2 |

### After round 415 (the CPU's share of a card frame, ADR 0109; `--windowed-check`, `tools/bench_world.py`, `blendity_stress --only world_like --quick`)

The GPU path's CPU share taken apart on SideRail's Scene view (presented by the card, 2560 x 1369): the baked corners
had been rebuilt and sent every frame since task 0197. The card's frame is the cheaper one on the real world now.

| Part of SideRail's Scene view frame | Before (ms) | After (ms) |
|---|---|---|
| the frame | 37.1 | 8.3 |
| the views' GPU path (the card's passes inside it) | 32.1 (1.3) | 3.6 (0.6) |
| the instances / the baked corners / the see-through triangles / the render call | 0.7 / 23.9 / 3.4 / 2.3 | 0.5 / 0.03 / 1.8 / 0.5 |
| the CPU's own Scene view | 18.8 | 18.8 |

| Row | Round 414 | Now |
|---|---|---|
| SideRail, Scene view (card / system ms) | 43.6 / 55.6 | 9.0 / 12.6 |
| SideRail, Scene + Game view | 80.9 / 86.8 | 34.3 / 36.5 (the filters on the CPU: round 416) |
| Shinano, Scene view | 7.4 / 11.6 | 7.0 / 10.7 |
| Stand-in, Scene view on the card (frame / GPU path ms) | 8.5 / 6.1 | 6.9 / 4.5 |
| Stand-in, Scene + Game view on the card | 25.2 / 12.7 | 23.9 / 10.3 |

### After round 414 (approximations on the card, ADR 0108; `blendity_stress --only world_like --quick`, `tools/bench_world.py`)

The card draws the stand-in and the real projects' views instead of refusing them for one material: the Scene view's
frame on the stand-in 25.4 -> 8.5 ms (the whole view had gone to the CPU for a see-through toon material), Scene + Game
36.3 -> 25.2 (the camera's filters still run on the CPU over the read-back picture: round 416); SideRail's Scene + Game
view 112 ms with the Game view refused -> 81 with it drawn by the card (still OVER: the filters, and the CPU's share of
the card frame - round 415). The approximations are listed in the status column.

| Row | Frame ms before | Frame ms now | GPU path ms now | Status now |
|---|---|---|---|---|
| Scene view, views on the CPU | 25.4 | 25.5 | 0 | CPU |
| Scene view, views on the card | 25.4 (refused) | 8.5 | 6.06 | GPU (approximated: a see-through toon material without its band edges and painted maps; Subsurface, Sheen and Coat approximated, Anisotropic ignored) |
| Scene + Game view (Bloom, Vignette, Grading), views on the CPU | 36.6 | 37.2 | 0 | CPU |
| Scene + Game view, views on the card | 36.3 (refused) | 25.2 | 12.67 | GPU (approximated: as above) |

| Project, row (`--windowed-check`, the pipeline with its bake first) | Round 411: card / system ms | Now: card / system ms |
|---|---|---|
| SideRail, Scene view | 36.33 / 52.79 | 43.6 / 55.6 |
| SideRail, Scene view, device CPU | 18.46 / 18.51 | 18.75 / 19.03 |
| SideRail, Scene + Game view | 112.45 / 111.51 (the Game view refused) | 80.87 / 86.84 (on the card) |
| Shinano, Scene view | 6.67 / 8.56 | 7.41 / 11.62 |
| Shinano, Scene view, device CPU | 18.79 / 18.88 | 19.27 / 19.09 |
| Shinano, Scene + Game view | 4.83 / 5.79 | 5.41 / 7.24 |

The real world's card frame is still slower than its CPU frame (43.6 against 18.8 ms): of the Scene view's 35.4 ms GPU
path the card's passes are 6.1 and the uploads 0.05 - about 29 ms is the CPU's work inside it (634 instances evaluated
every frame, the lightmapped corners rebuilt every frame, the see-through list sorted), which is round 415's work. (The
check's first numbers this round were the starter scene's: the startup's own open, on a worker since round 413, landed
after the check's `open`; the check settles before and after each command now.) The responsiveness rows kept round
413's state (Separate, Edit Mode on the 500k sphere, the obj import's landing and the stand-in's bake OVER).

### After round 413 (geometry and files on workers, ADR 0107; `blendity_stress --only responsiveness --quick`)

The geometry and file rows against round 411's baseline above. Separate's row is the one pass; the others are jobs
whose frames are the editor's own (an open's landing frame swaps the scene; an import's lands the objects).

| Row | Longest frame before (ms) | Longest frame now (ms) | Frames now | In the tray | Budget |
|---|---|---|---|---|---|
| Decimate on the 500k sphere | 881.6 | 8.6 | 1062 | Evaluating Parity Sphere | ok |
| Subdivide, 2 levels on the 50k sphere | 178.5 | 5.0 | 52 | Subdivide x2 | ok |
| DynaMesh at 128 on the 50k sphere | 101.8 | 4.8 | 138 | DynaMesh 128 | ok |
| Separate 10,000 joined cubes | 1115487.9 | 119.3 | 1 | - | OVER |
| Enter Edit Mode on the 500k sphere | 134.8 | 158.0 | 1 | Overlap check | OVER |
| Save the 500k sphere's scene | 171.3 | 3.5 | 151 | Saving big.scene | ok |
| Open the 500k sphere's scene | 202.0 | 1.4 | 261 | Opening big.scene | ok |
| Open the 10,000 cubes' scene | 102.5 | 1.1 | 168 | Opening cubes.scene | ok |
| Export the 50k sphere as obj | 122.8 | 6.6 | 176 | Writing sphere50k.obj | ok |
| Import the 50k sphere from obj | 201.6 | 71.7 | 145 | Reading sphere50k.obj | OVER |
| Import the 50k sphere from fbx | 109.2 | 38.3 | 62 | Reading sphere50k.fbx | ok |
| Import the 50k sphere from glb | 114.3 | 24.4 | 104 | Reading sphere50k.glb | ok |
| Export the 50k sphere as usda | 122.9 | 3.5 | 174 | Writing sphere50k.usda | ok |
| Import the 50k sphere from usda | 182.8 | 47.8 | 161 | Reading sphere50k.usda | ok |

3 still over the budget: Separate 10,000 joined cubes, Enter Edit Mode on the 500k sphere, Import the 50k sphere from obj (said in the spec's Not done).

### After round 412 (renders and bakes on workers, ADR 0106; `blendity_stress --only responsiveness --quick`)

The rendering and baking rows against round 411's baseline above: the longest frame while the operation ran. A job's
frames are the editor's own frames now (the worker's work is off them); the one frame left near the budget is the
stand-in's bake's start, which gathers 180 parts' copies and the probes' box (round 413 looks at the gathering with the
geometry rows). The frame counts grow because the work takes frames instead of one stall: the comparison's "frames"
column reads that as a regression until the baseline is refreshed in round 420.

| Row | Longest frame before (ms) | Longest frame now (ms) | Frames now | In the tray | Budget |
|---|---|---|---|---|---|
| F12 rasterized, 400 spheres | 267.1 | 6.8 | 41 | Render | ok |
| F12 path traced, 400 spheres, 4 samples | 196.0 | 2.6 | 197 | Render | ok |
| Render Animation, 4 frames | 51.9 | 14.3 | 3 | Rendering animation | ok |
| the camera sequence, 4 cameras | 109.3 | 13.0 | 43 | Rendering camera sequence | ok |
| Generate Lighting, 50 cubes | 16.1 | 6.1 | 12 | Baking lighting | ok |
| Generate Lighting on the stand-in | 2376.7 | 51.0 | 1755 | Baking lighting | OVER |
| F12 rasterized, the stand-in | 91.6 | 4.0 | 46 | Render | ok |
| Bake Textures at 512 | 112.1 | 4.6 | 32 | Bake Textures | ok |
| a surface's first evaluation | 118.3 | 42.6 | 101 | Surface | ok |

1 of these rows still OVER: see the spec.

### The real projects (round 411, `tools/bench_world.py`, measured locally - the packages are the user's, never committed)

Each step's total and its longest frame: a step with 0 frames ran inside its command with no frame drawn, so the whole
time is one stall. The views' rows: `--windowed-check`, the mean frame presented by the card and by the system, 1.0 = the
view drew on the card, 0.0 = on the CPU (the status says why).

**SideRail (the world, `SideRail.unity`, 634 objects)**

| step | total ms | frames | longest frame ms |
|---|---|---|---|
| start | 0 | 1 | 438.3 |
| open scene | 789 | 0 | 788.6 |
| unity modelids | 54 | 0 | 54.2 |
| unity lightmaps | 11544 | 0 | 11544.0 |
| budget | 7473 | 0 | 7472.6 |
| generate lighting | 129229 | 1 | 128391.3 |
| F12 (raster) | 82 | 0 | 81.8 |
| export glb | 5901 | 0 | 5900.9 |
| export unitypackage | 19121 | 0 | 19120.6 |

Jobs the tray listed: Render

| views | card ms | system ms | views on the card | status |
|---|---|---|---|---|
| Scene view | 36.33 | 52.79 | 1.0 | GPU: NVIDIA GeForce RTX 4070 SUPER |
| Scene view, device CPU | 18.46 | 18.51 | 0.0 | CPU (Viewport Device) |
| Scene + Game view | 112.45 | 111.51 | 0.0 | GPU: NVIDIA GeForce RTX 4070 SUPER; CPU: a picture kept in linear light with see-through surfaces |

**Shinano (the avatar, `Shinano.prefab`)**

| step | total ms | frames | longest frame ms |
|---|---|---|---|
| start | 0 | 1 | 435.0 |
| import prefab | 1464 | 0 | 1464.5 |
| unity modelids | 23 | 0 | 22.8 |
| budget | 4720 | 0 | 4720.0 |
| generate lighting | 0 | 0 | 0.2 |
| F12 (raster) | 3295 | 0 | 3295.1 |
| export glb | 448 | 0 | 448.4 |
| export unitypackage | 8340 | 0 | 8340.5 |

Jobs the tray listed: Render

| views | card ms | system ms | views on the card | status |
|---|---|---|---|---|
| Scene view | 6.67 | 8.56 | 1.0 | GPU: NVIDIA GeForce RTX 4070 SUPER |
| Scene view, device CPU | 18.79 | 18.88 | 0.0 | CPU (Viewport Device) |
| Scene + Game view | 4.83 | 5.79 | 1.0 | GPU: NVIDIA GeForce RTX 4070 SUPER |

## Pass 15: every editor feature against Blender 5.2 (tasks 0201-0212)

The stress section `blender_parity` and `tools/bench_blender.py --parity` (task 0201) time the same 59 operations in
both programs, on scenes built alike, under the same names. Run `tools/bench.bat` on a quiet machine.
- **An editor row** in Blendity: the console command, the frame that shows it and the frame after, each less an idle
  frame, with the views on the GPU. "Of it the operator alone" is the command without its frames.
- **In Blender:** the operator, the undo step its editor pushes, and the depsgraph update, run headless.

Each row's two methods are in its last columns. Task 0203 (docs/tasks/0203-parity-causes.md) gives the cause of every
row where Blendity is 1.25x or more behind, and the task that fixes it.

<!-- pass15-table -->
59 rows; Blendity behind on 17.

**Files**

| row | Blendity | of it the operator alone | Blender 5.2.2 LTS | ratio | Blendity's method | Blender's method |
|---|---|---|---|---|---|---|
| Save a scene: 10,000 cubes | 25.5 ms | - | 23.0 ms | Blendity 1.1x behind | the scene's text written to a file (3.2 MB); Blendity's .scene | wm.save_as_mainfile, uncompressed (15.2 MB written); Blendity's row: its .scene text written |
| Open it: 10,000 cubes | 64.6 ms | - | 534.2 ms | Blendity 8.3x ahead | the file read and parsed into a scene (not swapped into an editor) | wm.open_mainfile without its UI; Blendity's row: the file read and parsed into a scene, not swapped into an editor |
| Save a scene: a 500k-face mesh | 141.1 ms | - | 21.6 ms | Blendity 6.5x behind | the scene's text written to a file (76.2 MB); Blendity's .scene | wm.save_as_mainfile, uncompressed (48.6 MB written); Blendity's row: its .scene text written |
| Open it: a 500k-face mesh | 132.3 ms | - | 26.7 ms | Blendity 5.0x behind | the file read and parsed into a scene (not swapped into an editor) | wm.open_mainfile without its UI; Blendity's row: the file read and parsed into a scene, not swapped into an editor |
| Export the 50k sphere as OBJ | 112.1 ms | - | 44.7 ms | Blendity 2.5x behind | export_file, 16.2 MB written | the exporter's operator at its defaults (7.4 MB written) |
| Import the 50k sphere from OBJ | 44.7 ms | - | 36.7 ms | Blendity 1.2x behind | import_model, an object made for each mesh (50.2k faces read) | the importer's operator at its defaults + the depsgraph update (50176 faces read) |
| Export the 50k sphere as FBX | 23.7 ms | - | 75.5 ms | Blendity 3.2x ahead | export_file, 10.5 MB written | the exporter's operator at its defaults (2.0 MB written) |
| Import the 50k sphere from FBX | 14.8 ms | - | 76.0 ms | Blendity 5.1x ahead | import_model, an object made for each mesh (50.2k faces read) | the importer's operator at its defaults + the depsgraph update (50176 faces read) |
| Export the 50k sphere as glTF (GLB) | 32.3 ms | - | 82.1 ms | Blendity 2.5x ahead | export_file, 3.3 MB written | the exporter's operator at its defaults (7.6 MB written) |
| Import the 50k sphere from glTF (GLB) | 33.9 ms | - | 362.6 ms | Blendity 10.7x ahead | import_model, an object made for each mesh (99.8k faces read) | the importer's operator at its defaults + the depsgraph update (99840 faces read) |
| Export the 50k sphere as STL | 30.2 ms | - | 12.4 ms | Blendity 2.4x behind | export_file, 4.8 MB written | the exporter's operator at its defaults (5.0 MB written) |
| Import the 50k sphere from STL | 24.8 ms | - | 20.5 ms | Blendity 1.2x behind | import_model, an object made for each mesh (99.8k faces read) | the importer's operator at its defaults + the depsgraph update (99840 faces read) |
| Export the 50k sphere as PLY | 38.2 ms | - | 7.2 ms | Blendity 5.3x behind | export_file, 3.0 MB written | the exporter's operator at its defaults (1.9 MB written) |
| Import the 50k sphere from PLY | 42.2 ms | - | 6.0 ms | Blendity 7.1x behind | import_model, an object made for each mesh (50.2k faces read) | the importer's operator at its defaults + the depsgraph update (50176 faces read) |
| Export the 50k sphere as USD (USDA) | 113.2 ms | - | 253.1 ms | Blendity 2.2x ahead | export_file, 14.7 MB written | the exporter's operator at its defaults (13.8 MB written) |
| Import the 50k sphere from USD (USDA) | 51.9 ms | - | 213.5 ms | Blendity 4.1x ahead | import_model, an object made for each mesh (50.2k faces read) | the importer's operator at its defaults + the depsgraph update (50176 faces read) |

**Objects**

| row | Blendity | of it the operator alone | Blender 5.2.2 LTS | ratio | Blendity's method | Blender's method |
|---|---|---|---|---|---|---|
| Select all, 10,000 objects | 3.3 ms | 0.740 ms | 32.7 ms | Blendity 10.0x ahead | selectall (every object with a mesh) | object.select_all + the depsgraph update; Blendity's row: selectall and the frame that shows it |
| Duplicate 10,000 objects | 68.5 ms | 14.8 ms | 1525.2 ms | Blendity 22.3x ahead | duplicate on every object selected (Blendity's copies share their meshes, copy on write), one run; undone outside the timer | object.duplicate linked (Alt+D: the copies share the mesh, as Blendity's copy-on-write copies do; Shift+D would copy 10,000 meshes) + its undo step + the depsgraph update; undone outside the timer |
| Delete 10,000 objects | 14.2 ms | 14.2 ms | 7714.0 ms | Blendity 541.3x ahead | delete on every object selected; undone outside the timer | object.delete + its undo step + the depsgraph update; undone outside the timer |
| Undo of the delete, 10,000 objects | 24.8 ms | 6.7 ms | 387.3 ms | Blendity 15.6x ahead | undo of the delete (the scene's snapshot restored) | ed.undo of the delete (the memfile step read back) + the depsgraph update |

**Edit Mode, 50k faces**

| row | Blendity | of it the operator alone | Blender 5.2.2 LTS | ratio | Blendity's method | Blender's method |
|---|---|---|---|---|---|---|
| Enter Edit Mode (50k faces) | 12.9 ms | 0.030 ms | 15.7 ms | Blendity 1.2x ahead | edit vertex, its caches cold (a fresh copy of the mesh) | mode_set(EDIT) + the depsgraph update (the Mesh made a BMesh); headless Blender builds no draw cache |
| Select all (50k faces) | 3.6 ms | 0.010 ms | 2.6 ms | Blendity 1.4x behind | Edit Mode's Select All (its shortcut's action, Ctrl+A / A) | mesh.select_all + the depsgraph update (no undo step timed: Blendity's selection pushes none) |
| Select linked from one face (50k faces) | 12.0 ms | 8.0 ms | 15.7 ms | Blendity 1.3x ahead | editop select_linked from face 100 (the whole sphere) | mesh.select_linked from face 100 + the depsgraph update |
| Extrude three faces (50k faces) | 25.1 ms | 3.1 ms | 30.0 ms | Blendity 1.2x ahead | editop extrude on faces 100-102 (0.5 along their normal) | mesh.extrude_region_shrink_fatten on faces 100-102, 0.5 along their normals + its undo step + the depsgraph update; undone outside the timer |
| Inset three faces (50k faces) | 26.7 ms | 4.8 ms | 24.1 ms | Blendity 1.1x behind | editop inset, region, thickness 0.01 | mesh.inset, region, thickness 0.01 + its undo step + the depsgraph update; undone outside the timer |
| Bevel three faces' edges (50k faces) | 30.0 ms | 8.2 ms | 31.7 ms | Blendity 1.1x ahead | editop bevel on faces 100-102's edges, width 0.005, 3 segments | mesh.bevel on faces 100-102's edges, offset 0.005, 3 segments + its undo step + the depsgraph update; undone outside the timer |
| Loop cut (50k faces) | 31.6 ms | 11.8 ms | 61.9 ms | Blendity 2.0x ahead | editop loopcut, 1 cut, through a meridian edge at the equator (a ring of 256 faces cut) | mesh.loopcut_slide, 1 cut, through the meridian edge at the equator (a ring of 256 faces) + its undo step + the depsgraph update; undone outside the timer |
| Subdivide every edge (50k faces) | 133.9 ms | 80.4 ms | 205.1 ms | Blendity 1.5x ahead | editop subdivide_edges, 1 cut, everything selected | mesh.subdivide, 1 cut, everything selected + its undo step + the depsgraph update; undone outside the timer |
| Undo of the subdivide (50k faces) | 14.4 ms | 14.4 ms | 33.8 ms | Blendity 2.3x ahead | undo of subdivide_edges (the mesh before it restored) | ed.undo of mesh.subdivide + the depsgraph update |
| Merge by distance, everything (50k faces) | 53.7 ms | 30.5 ms | 41.2 ms | Blendity 1.3x behind | editop merge_distance, 0.001, everything selected (the rings beside the poles merge: their vertices are closer than 0.001) | mesh.remove_doubles, 0.001, everything selected (the rings beside the poles merge) + its undo step + the depsgraph update; undone outside the timer |
| Triangulate every face (50k faces) | 44.8 ms | 14.0 ms | 68.3 ms | Blendity 1.5x ahead | editop triangulate_faces, everything selected | mesh.quads_convert_to_tris, everything selected + its undo step + the depsgraph update; undone outside the timer |
| Undo of the triangulate (50k faces) | 6.3 ms | 0.080 ms | 22.9 ms | Blendity 3.6x ahead | undo of triangulate_faces | ed.undo of mesh.quads_convert_to_tris + the depsgraph update |
| Exit Edit Mode (50k faces) | 1.9 ms | 0.010 ms | 4.0 ms | Blendity 2.0x ahead | edit off | mode_set(OBJECT) + the depsgraph update (the BMesh written back to the Mesh) |

**Edit Mode, 500k faces**

| row | Blendity | of it the operator alone | Blender 5.2.2 LTS | ratio | Blendity's method | Blender's method |
|---|---|---|---|---|---|---|
| Enter Edit Mode (500k faces) | 99.7 ms | 0.070 ms | 182.0 ms | Blendity 1.8x ahead | edit vertex, its caches cold (a fresh copy of the mesh) | mode_set(EDIT) + the depsgraph update (the Mesh made a BMesh); headless Blender builds no draw cache |
| Select all (500k faces) | 27.8 ms | 0.080 ms | 23.1 ms | Blendity 1.2x behind | Edit Mode's Select All (its shortcut's action, Ctrl+A / A) | mesh.select_all + the depsgraph update (no undo step timed: Blendity's selection pushes none) |
| Select linked from one face (500k faces) | 134.0 ms | 103.3 ms | 184.9 ms | Blendity 1.4x ahead | editop select_linked from face 100 (the whole sphere) | mesh.select_linked from face 100 + the depsgraph update |
| Extrude three faces (500k faces) | 220.8 ms | 29.4 ms | 353.1 ms | Blendity 1.6x ahead | editop extrude on faces 100-102 (0.5 along their normal) | mesh.extrude_region_shrink_fatten on faces 100-102, 0.5 along their normals + its undo step + the depsgraph update; undone outside the timer |
| Inset three faces (500k faces) | 249.3 ms | 42.9 ms | 229.8 ms | Blendity 1.1x behind | editop inset, region, thickness 0.01 | mesh.inset, region, thickness 0.01 + its undo step + the depsgraph update; undone outside the timer |
| Merge by distance, everything (500k faces) | 598.7 ms | 394.6 ms | 495.6 ms | Blendity 1.2x behind | editop merge_distance, 0.001, everything selected (the rings beside the poles merge: their vertices are closer than 0.001) | mesh.remove_doubles, 0.001, everything selected (the rings beside the poles merge) + its undo step + the depsgraph update; undone outside the timer |
| Triangulate every face (500k faces) | 467.0 ms | 125.0 ms | 679.7 ms | Blendity 1.5x ahead | editop triangulate_faces, everything selected | mesh.quads_convert_to_tris, everything selected + its undo step + the depsgraph update; undone outside the timer |
| Undo of the triangulate (500k faces) | 67.8 ms | 0.210 ms | 245.9 ms | Blendity 3.6x ahead | undo of triangulate_faces | ed.undo of mesh.quads_convert_to_tris + the depsgraph update |
| Exit Edit Mode (500k faces) | 9.0 ms | 0.020 ms | 40.9 ms | Blendity 4.6x ahead | edit off | mode_set(OBJECT) + the depsgraph update (the BMesh written back to the Mesh) |

**Modifiers**

| row | Blendity | of it the operator alone | Blender 5.2.2 LTS | ratio | Blendity's method | Blender's method |
|---|---|---|---|---|---|---|
| Modifier: Subdivision level 1 on the 50k sphere | 8.1 ms | - | 107.6 ms | Blendity 13.3x ahead | SubdivisionSurface levels 1 (Blendity's own Catmull-Clark); 200.2k faces out | Subdivision Surface, viewport level 1, the limit surface off (OpenSubdiv on the CPU; the sphere's poles have 256 edges), the depsgraph update and the evaluated mesh read (a subdivision is built when read); 200192 faces out |
| Modifier: Subdivision level 2 on the 50k sphere | 36.6 ms | - | 799.0 ms | Blendity 21.8x ahead | SubdivisionSurface levels 2; 800.8k faces out | Subdivision Surface, viewport level 2, the limit surface off, the depsgraph update and the evaluated mesh read (a subdivision is built when read); 800768 faces out |
| Modifier: Mirror on the 50k sphere | 3.8 ms | - | 7.0 ms | Blendity 1.9x ahead | MirrorModifier on X, merging at 0.001; 100.3k faces out | Mirror on X, merging at 0.001, the depsgraph update and the evaluated mesh read (a subdivision is built when read); 100344 faces out |
| Modifier: Array x10 on the 50k sphere | 8.1 ms | - | 11.2 ms | Blendity 1.4x ahead | ArrayModifier, 10 copies a mesh-size apart; 501.8k faces out | Array, 10 copies a mesh-size apart, the depsgraph update and the evaluated mesh read (a subdivision is built when read); 501760 faces out |
| Modifier: Solidify on the 50k sphere | 7.5 ms | - | 11.6 ms | Blendity 1.5x ahead | SolidifyModifier, 0.01 thick, rim filled; 100.4k faces out | Solidify, 0.01 thick, rim filled, the depsgraph update and the evaluated mesh read (a subdivision is built when read); 100352 faces out |
| Modifier: Bevel on the 50k sphere | 618.8 ms | - | 522.5 ms | Blendity 1.2x behind | BevelModifier, width 0.001, 1 segment, every edge (no angle limit); 200.2k faces out | Bevel, width 0.001, 1 segment, every edge (no limit), the depsgraph update and the evaluated mesh read (a subdivision is built when read); 200194 faces out |
| Modifier: Decimate 0.5 on the 50k sphere | 52.6 ms | - | 162.3 ms | Blendity 3.1x ahead | DecimateModifier collapse, ratio 0.5 (meshoptimizer); 49.9k faces out | Decimate collapse, ratio 0.5, the depsgraph update and the evaluated mesh read (a subdivision is built when read); 32109 faces out |
| Modifier: Boolean union with a second 50k sphere on the 50k sphere | 158.4 ms | - | 79.8 ms | Blendity 2.0x behind | BooleanModifier union (Manifold, with Blender's libraries); 70.0k faces out | Boolean union, the Manifold solver (Blendity's too), the depsgraph update and the evaluated mesh read (a subdivision is built when read); 69952 faces out |
| Modifier: Subdivision level 1 on a 24,576-quad cube | 5.1 ms | - | 48.9 ms | Blendity 9.6x ahead | SubdivisionSurface levels 1 on a cube cut 64 x 64 a side; 98.3k faces out | Subdivision Surface level 1, the limit surface off, on a cube cut 64 x 64 a side; 98304 faces out |
| Modifier stack again after a vertex moved (Subdivision 1 + Mirror) | 21.7 ms | - | 97.5 ms | Blendity 4.5x ahead | one vertex moved, the stack evaluated again | one vertex moved, mesh.update, the depsgraph update and the evaluated mesh read |

**UV, animation, physics**

| row | Blendity | of it the operator alone | Blender 5.2.2 LTS | ratio | Blendity's method | Blender's method |
|---|---|---|---|---|---|---|
| Unwrap the 50k sphere | 632.4 ms | - | 2549.3 ms | Blendity 4.0x ahead | unwrap_lscm (Blender's Conformal), a seam down one meridian, margin 0.02 (Eigen sparse Cholesky; 1 charts) | uv.unwrap, Conformal (LSCM, Blendity's), a seam down one meridian, margin 0.02 |
| A frame of 1,000 keyframed objects | 0.400 ms | - | 3.8 ms | Blendity 9.4x ahead | apply_clip at a new frame each time (3 Position tracks of 3 keys per object) | scene.frame_set at a new frame each time (location keys on frames 1, 30, 60), the depsgraph update included |
| Ten shape keys on the 50k sphere, evaluated | 0.560 ms | - | 0.984 ms | Blendity 1.8x ahead | the basis copied and apply_shape_keys, every key at 0.5 | one key's value changed, the depsgraph update that mixes all ten |
| 1,000 rigid boxes falling: a frame | 0.430 ms | - | 10.0 ms | Blendity 23.2x ahead | Scene::update at 60 Hz, one step a frame, mean of the first 30 frames (Jolt) | scene.frame_set through the first 30 frames at 60 fps (Bullet, 1 substep a frame, 10 solver iterations), mean |

**Rendering and memory**

| row | Blendity | of it the operator alone | Blender 5.2.2 LTS | ratio | Blendity's method | Blender's method |
|---|---|---|---|---|---|---|
| Memory: 10,000 cubes | 8.3 MB | - | 338.3 MB | Blendity 41.0x ahead | the resident set's growth when the scene is made (one shared cube mesh; objects with transforms, no editor state; run first in the section, but after any section before it) | the resident set's growth when the scene is made (one shared cube mesh) and evaluated |
| Memory: a 500k-face mesh | 150.4 MB | - | 464.6 MB | Blendity 3.1x ahead | the resident set's growth for the mesh and its render mesh | the resident set's growth for the mesh and its evaluated copy (headless: no draw cache) |
| F12 at 1920x1080, 400 spheres (raster) | 72.3 ms | - | 215.7 ms | Blendity 3.0x ahead | render, engine raster (the CPU's reference raster, supersampled), stress 400 Sphere (an 8 x 8 x 7 grid of 24 x 16 spheres, 8 materials) under the starter scene's light | render.render with EEVEE at its default 64 samples, Blendity's stress 400 Sphere built alike (a sun for its starter light) |
<!-- /pass15-table -->

**With a window** (task 0202, `tools/bench_ui.py`): both programs at the same window size and on the same scenes.
- **Blendity:** draws its views again every frame, presented by the card.
- **Blender:** draws its window once a frame, the view nudged between frames: with a still view it shows its
  finished picture instead of drawing the scene.

(After task 0206, playback without the bookkeeping: 1,000 keyframed objects 11.7 -> 4.0 ms; Blender 11.3.)
(After task 0205, Edit Mode's cage kept on the card: on the 500k sphere 11.7 -> 6.0 ms, Face mode 22.1 -> 8.2.)
(After task 0204, the views' frames left running on the card. Before it: the 50k sphere 6.0 ms, the 500k 8.2, a million
triangles 6.3 / 6.4, 10,000 cubes 20.1, Edit Mode 6.2 / 16.6, playback 17.4.)

<!-- pass15-ui-table -->
| row | Blendity | Blender 5.2.2 LTS | ratio | Blendity's method | Blender's method |
|---|---|---|---|---|---|
| Window: 50k-face sphere, Solid | 3.1 ms | 4.7 ms | Blendity 1.5x ahead | --windowed-check --command "benchscene sphere50k" --command "shading solid": the views drawn again every frame, presented by the card, 200 frames, the window 2560x1369 | wm.redraw_timer DRAW_WIN_SWAP once a frame, the view nudged 1e-4 between (so the scene is drawn again, not the finished picture shown), 200 frames after 10 warm (and EEVEE's shaders compiled), the window 2560x1361 |
| Window: 500k-face sphere, Solid | 4.3 ms | 4.8 ms | Blendity 1.1x ahead | --windowed-check --command "benchscene sphere500k" --command "shading solid": the views drawn again every frame, presented by the card, 200 frames, the window 2560x1369 | wm.redraw_timer DRAW_WIN_SWAP once a frame, the view nudged 1e-4 between (so the scene is drawn again, not the finished picture shown), 200 frames after 10 warm (and EEVEE's shaders compiled), the window 2560x1361 |
| Window: a million triangles, Solid | 3.3 ms | 4.2 ms | Blendity 1.3x ahead | --windowed-check --command "benchscene million" --command "shading solid": the views drawn again every frame, presented by the card, 200 frames, the window 2560x1369 | wm.redraw_timer DRAW_WIN_SWAP once a frame, the view nudged 1e-4 between (so the scene is drawn again, not the finished picture shown), 200 frames after 10 warm (and EEVEE's shaders compiled), the window 2560x1361 |
| Window: a million triangles, Material Preview / Shaded | 3.4 ms | 5.5 ms | Blendity 1.6x ahead | --windowed-check --command "benchscene million" --command "shading shaded": the views drawn again every frame, presented by the card, 200 frames, the window 2560x1369 | wm.redraw_timer DRAW_WIN_SWAP once a frame, the view nudged 1e-4 between (so the scene is drawn again, not the finished picture shown), 200 frames after 10 warm (and EEVEE's shaders compiled), the window 2560x1361 |
| Window: 10,000 cubes, Solid | 14.9 ms | 25.5 ms | Blendity 1.7x ahead | --windowed-check --command "benchscene cubes10k" --command "shading solid": the views drawn again every frame, presented by the card, 200 frames, the window 2560x1369 | wm.redraw_timer DRAW_WIN_SWAP once a frame, the view nudged 1e-4 between (so the scene is drawn again, not the finished picture shown), 200 frames after 10 warm (and EEVEE's shaders compiled), the window 2560x1361 |
| Window: Edit Mode on the 50k sphere | 3.1 ms | 5.0 ms | Blendity 1.6x ahead | --windowed-check --command "benchscene sphere50k" --command "shading solid" --command "edit vertex": the views drawn again every frame, presented by the card, 200 frames, the window 2560x1369 | wm.redraw_timer DRAW_WIN_SWAP once a frame, the view nudged 1e-4 between (so the scene is drawn again, not the finished picture shown), 200 frames after 10 warm (and EEVEE's shaders compiled), the window 2560x1361 |
| Window: Edit Mode on the 500k sphere | 5.6 ms | 4.9 ms | Blendity 1.1x behind | --windowed-check --command "benchscene sphere500k" --command "shading solid" --command "edit vertex": the views drawn again every frame, presented by the card, 200 frames, the window 2560x1369 | wm.redraw_timer DRAW_WIN_SWAP once a frame, the view nudged 1e-4 between (so the scene is drawn again, not the finished picture shown), 200 frames after 10 warm (and EEVEE's shaders compiled), the window 2560x1361 |
| Window: playing 1,000 keyframed objects | 4.1 ms | 11.2 ms | Blendity 2.7x ahead | --windowed-check --command "benchscene keyed1k" --command "shading solid" --command "anim play": the views drawn again every frame, presented by the card, 200 frames, the window 2560x1369 | each frame scene.frame_set (the next of 60) and wm.redraw_timer DRAW_WIN_SWAP once, the view nudged 1e-4, 200 frames, the window 2560x1361 |
| Starting up: the first frame, then quit | 492.8 ms | 2795.5 ms | Blendity 5.7x ahead | Blendity --startup-check (the scratch project, three frames: the card presents one behind), the process's wall time, mean of 3 | blender --factory-startup drawing and swapping its window once at its first event loop, then os._exit, the process's wall time, mean of 3 |

<!-- /pass15-ui-table -->

## Pass 14: the views native on the GPU (tasks 0192-0200, ADR 0061)
The user asked for the views to run on the GPU natively, like Blender's viewport, with the CPU as the fallback.

### After task 0199 (Blender's own viewport against Blendity's window)
- A whole window drawn and shown, a frame: Blender 5.2.2 `tools/bench_blender.py --viewport` (`wm.redraw_timer`
  DRAW_WIN_SWAP, 200 after 10 warm, its window 2560 x 1361) against `Blendity --windowed-check` (400 frames, the
  Scene view drawn each, 2560 x 1369):

  | Scene | Blender 5.2.2 | Blendity, the card | Blendity, the system presenting |
  |---|---|---|---|
  | The starter scene (a cube; Blender's Solid) | 4.66 ms | 5.57 ms | 6.81 ms |
  | 400 spheres through the camera, Solid | 5.00 ms | 7.42 ms | 8.68 ms |
  | 400 spheres, Material Preview / Shaded | 6.70 ms | 7.51 ms | 8.62 ms |

- Corrected in task 0202: Blender's column first timed a still view (3.98-4.70, 4.34-4.39 and 4.41-5.23 ms), where
  Workbench and EEVEE show their finished picture without drawing the scene. The view is now nudged between frames.
- Blendity's canvas alone, idle: 1.69-1.98 ms by the card.

### After task 0198 (the UI's 2D measured; presenting made cheaper)
- `Blendity --windowed-check` (a real 2560 x 1369 window, RTX 4070 SUPER), the views unchanged:

  | A frame | The card | The system |
  |---|---|---|
  | The canvas idle | 1.69 ms (2.04-2.11 before) | 1.55-1.60 ms |
  | The canvas presented whole | 3.03 ms (6.02-6.42 before) | 2.61-2.98 ms |
  | The Scene view drawn every frame | 5.54 ms (6.32 before) | 6.84 ms |

- stress `ui_2d` at 4K (2,000 objects in the Hierarchy): the canvas 2.0-2.7 ms.
  - Scrolling: 63 % of rows changed, but 5 % of the pixels by tiles; 6.38 -> 3.41 ms in all.
  - Resizing: 5.92 ms.
- The card's first open after a shader change: 35.3 -> 32.8 s (in parallel; spirv-opt on four large fragment
  shaders). Warm: 120-133 ms.

### After task 0197, part 2 (camera filters over the card's picture)
- stress editor_render, this round's scene: colour grading, bloom and edge outline on the Main Camera, an icosphere moved
  each frame, with the 50k-face sphere (RTX 4070 SUPER, headless):
  - views on the CPU (all of them before this round): 44.53 ms a frame;
  - views on the card: 42.09 ms, 33 views on the card and none on the CPU.
- The filters' own passes, which stay the CPU's, are most of the Game view's time: 24.49 ms against 25.41.
- The Scene view's 3D: 9.72 ms against 5.50.

### After task 0197, part 1 (lightmaps and probes on the card)
- tests/test_gpu.cpp round 216, the Scene view's own time a frame, warm (RTX 4070 SUPER, a test run, not a quiet
  machine):

  | Scene | CPU | Card |
  |---|---|---|
  | Baked floor, wall and box with a probe-lit ball | 1.49 ms | 0.69 ms |
  | Realtime lightmaps | 4.16 ms | 1.80 ms |

- Cold, the card's first frames cost 21-26 ms each: the lightmap pages go up, and the plane and probe volume are made.
- A probe volume is re-sent whole on every live update. For the volumes the card takes (up to 262,144 probes, 54 MB)
  that is a copy of up to that much a frame while live probes catch up.

### After task 0196 (toon maps and live procedurals on the card)
- stress editor_render, this round's scene: toon materials with a shade map, inner lines, a specular mask and the hair
  highlight on the icospheres, one moved each frame, with the 50k-face sphere (RTX 4070 SUPER, headless):
  - views on the CPU (all of them before this round): 24.10 ms a frame;
  - views on the card: 11.19 ms, 33 views on the card and none on the CPU;
  - the Scene view's own share: 9.31 ms against 4.43.

### After task 0195 (fewer views on the CPU)
- stress editor_render, this round's scene: glass, transparent and axis-material icospheres, one moved each frame, with
  the 50k-face sphere (RTX 4070 SUPER, headless, so every picture is read back):

  | Shading | Views on the CPU (all of them, before this round) | Views on the card | Views on the card / on the CPU |
  |---|---|---|---|
  | Shaded | 33.27 ms a frame | 27.07 ms | 33 / 0 |
  | Solid | 28.81 ms | 25.07 ms | 33 / 0 |

- The Scene view's own share:
  - Shaded: 14.14 ms on the CPU against 9.68 on the card.
  - Solid: 8.34 against 8.85. The CPU's Gouraud Solid is cheap, and headless the card's picture is copied back, which
    the presented window of task 0193 doesn't do.

### After task 0193 (the card presents the windows)
- `Blendity --windowed-check` (a real 2560 x 1369 window, the starter scene, the Scene view drawn every frame, RTX 4070
  SUPER): 3.27 ms a frame presented by the card, 3.69 ms presented by the system.
- stress gpu_raster (a 1080p window, the editor_render scene, drawn and presented each frame): RTX 4070 SUPER 0.65 ms,
  RTX 3060 Ti 2.23 ms; the CPU's view drawn and its rows presented through GDI 16.75 ms.
- The first open of the card in a fresh profile: 5.7 s (shaders compiled cold); the views draw on the CPU until then.

### After task 0192 (the overlays on the card)
- With GPU views (stress editor_render, the RTX 4070 SUPER), the overlays' CPU time:
  - Edit Mode's Face mode: 3.2-3.6 -> 0.2 ms a frame (the card draws the grid, the wires, the outline and the face
    dots with the picture);
  - entering Edit Mode: 0.2 ms.
- The Edit Mode rows with GPU views:
  - entering: 16.2-18.6 ms (was 18.6-21.5);
  - extrude: 37.5-38.8 (38.1-41.6);
  - undo: 11.6-14.8 (13.0-14.5);
  - Select More: 8.3-8.6 (8.6-11.0);
  - a Move gizmo drag's GPU path: 1.44 ms a frame.


All numbers come from `blendity_stress` (full run, about 130 s with Blender's libraries, which add the library-vs-fallback comparisons) on the development machine: **AMD Ryzen 9 5900XT (16 cores / 32 threads), Windows 11, MSVC 14.51 `/O2`**. Re-run it on your own machine:

```
dist/windows/blendity_stress            # full run → stress/results/report_<date>.md + .csv
dist/windows/blendity_stress --quick    # ~3 s (CI)
dist/windows/blendity_stress --only raster
```

The raw reports are in [`stress/results/`](../stress/results/): the first pass in `report_20261006_001100.md`, the rendering/UV/modeling pass in `report_20261006_091049.md`, and the libraries + bare-metal pass in `report_20261006_233746.md` (`latest.md`, about 130 s).

## Pass 13: Blender 5.2 as the benchmark, measured on this machine (task 0178)

The user asked for Blender as the benchmark. Until this pass the passes compared mechanisms with Blender's, never
numbers measured side by side. `tools/bench.bat` now runs Blendity's stress sections (`editor_render`, `gpu`, `uv`,
`bake`, `serialization`) and `tools/bench_blender.py` inside the installed Blender 5.2 headless, on the same scenes,
and `tools/bench_table.py` writes the table below between its markers. Every row's method column says what each
side does that the other doesn't (the Edit Mode rows take Blendity's operator alone: its frame less the frame
after; headless Blender draws no viewport, so there is no playback row). Numbers are from a quiet machine (AMD
5900XT, one card used, the RTX 4070 SUPER, a 3060 Ti beside it idle, Blender 5.2.2); a busy one inflates Blender's many times over. Later performance tasks
quote their row before / after / Blender.

<!-- pass13-table -->
| row | Blendity | Blender 5.2.2 LTS | ratio | the method's difference |
|---|---|---|---|---|
| Entering Edit Mode, 50k faces, caches cold (Blendity: the frame it costs less the frame after) | 24.7 ms | 17.9 ms | Blendity 1.4x behind | mode_set(EDIT) + the depsgraph update, mean of 3 (the exit, Mesh <- BMesh, outside the timer); headless Blender builds no draw cache; Blendity's row: entering with its cage cache cold, the frame that draws it included, less the frame after |
| Extrude three faces, 50k faces (Blendity: its frame less the frame after) | 96.5 ms | 32.6 ms | Blendity 3.0x behind | bpy.ops.mesh.extrude_region_move on faces 100-102 + its undo step pushed (as Blendity's editop records one) + the depsgraph update, mean of 3, undone outside the timer; Blendity's row: editop extrude on the same three faces, the frame that draws it included, less the frame after |
| Select More, 50k faces (Blendity: its frame less the frame after) | 51.0 ms | 15.5 ms | Blendity 3.3x behind | bpy.ops.mesh.select_more from face 100 + the depsgraph update, mean of 3; Blendity's row: edittool select_more after the undo, the frame that draws it included, less the frame after |
| Undo of the extrude (the frame that restores the mesh; the cage rebuilt in the frame after, about 14 ms more, is not counted) | 23.8 ms | 16.4 ms | Blendity 1.5x behind | ed.undo of the extrude's step (pushed by hand: headless Blender's operators push none) + the depsgraph update, mean of 3, the face count checked to come back; Blendity's row: undo of the extrude (a whole-mesh copy restored), the frame that restores it; the cage rebuilt in the frame after (about 14 ms more) not counted |
| Path tracing the stress gpu scene at 1280x720 on the card's ray-tracing hardware (Cycles: OptiX) | 823.8 samples/s | 115.9 samples/s | Blendity 7.1x ahead | the stress gpu scene at 1280x720 (67 % of the frame covered), bpy.ops.render.render with 32, 64 and 128 samples (adaptive sampling and denoising off, 4 bounces), mean of 2 each after a warm render; samples/s from the slope of time over samples (the render's fixed cost, 311 ms, drops out as Blendity's row leaves out its upload; worst fit residual 8 ms); the card's ray-tracing hardware, like Blendity's ray-query row; one card: the 4070. A sample is not the same work on both sides: Cycles runs its Principled BSDF, light tree and image textures under a constant-colour world, Blendity its own integrator under its gradient sky |
| Path tracing the same scene with a software BVH (Blendity: a compute shader; Cycles: CUDA) | 122.0 samples/s | 87.0 samples/s | Blendity 1.4x ahead | the stress gpu scene at 1280x720 (67 % of the frame covered), bpy.ops.render.render with 32, 64 and 128 samples (adaptive sampling and denoising off, 4 bounces), mean of 2 each after a warm render; samples/s from the slope of time over samples (the render's fixed cost, 272 ms, drops out as Blendity's row leaves out its upload; worst fit residual 15 ms); Cycles' BVH2 in CUDA, a software BVH like Blendity's compute row; one card: the 4070. A sample is not the same work on both sides: Cycles runs its Principled BSDF, light tree and image textures under a constant-colour world, Blendity its own integrator under its gradient sky |
| Path tracing the same scene on the CPU (Blendity: Embree; Cycles: its CPU kernels) | 19.0 samples/s | 8.1 samples/s | Blendity 2.4x ahead | the stress gpu scene at 1280x720 (67 % of the frame covered), bpy.ops.render.render with 32, 64 and 128 samples (adaptive sampling and denoising off, 4 bounces), mean of 2 each after a warm render; samples/s from the slope of time over samples (the render's fixed cost, 192 ms, drops out as Blendity's row leaves out its upload; worst fit residual 23 ms); Cycles' CPU kernels, like Blendity's CPU row (Embree); the CPU, no card. A sample is not the same work on both sides: Cycles runs its Principled BSDF, light tree and image textures under a constant-colour world, Blendity its own integrator under its gradient sky |
| Smart UV Project, 50k faces | 42.1 ms | 50.1 ms | Blendity 1.2x ahead | bpy.ops.uv.smart_project at 66 degrees on the sphere in Edit Mode, mean of 3 after a warm call (its own pack is by bounding box); Blendity's row: uvops::smart_project on the same sphere, mean of 3 after a warm call |
| Pack Islands, 50k faces (both by bounding box) | 21.8 ms | 35.9 ms | Blendity 1.6x ahead | bpy.ops.uv.pack_islands after the project with shape_method AABB (bounding boxes, as Blendity packs) and rotation on, mean of 3; Blendity's row: uvops::pack_islands, mean of 3 |
| Lightmap bake, texels a second, both on the CPU (100 objects; Blendity: 122k texels in its charts; Blender: the same objects in one 1024 atlas, its charts' texels) | 561968.0 texels/s | 32030.8 texels/s | Blendity 17.5x ahead | bpy.ops.object.bake DIFFUSE direct + indirect, Cycles on the CPU (Blendity bakes on the CPU too), 64 samples, 2 bounces, under a sun and a constant sky, the floor and 100 cubes and spheres (each its own mesh) packed together into one 1024x1024 atlas by lightmap_pack outside the timer, after a warm 1-sample bake: 22.2 s for the 710,272 texels the charts cover (the atlas is 1,048,576), baked object by object; Blendity's row: stress bake's 100-object scene at 10 texels/m (122k texels), 64 indirect samples, 2 bounces, its UV generation and packing inside the timer |
| GLB export, 256 icospheres of 1,280 faces | 307.3 ms | 707.7 ms | Blendity 2.3x ahead | bpy.ops.export_scene.gltf GLB of 256 icospheres of 1,280 faces, smooth-shaded, each its own mesh data as Blendity's export writes them (6.2 MB written, with UVs), mean of 3 after a warm call; Blendity's row: export_file GLB of the same scene, mean of 3 after a warm call; Blendity wrote 13.2 MB |
<!-- /pass13-table -->

### GPU busy before the async pipeline (task 0159, the baseline for 0160-0163)
- The views on the GPU, moving an object (stress editor_render): the card worked 0.28 ms of the 4.09 ms GPU path a frame (7 %; shadow 0.09, g-buffer 0.14, lighting 0.06), the read-back 0.85 ms, the rest waiting.
- Path tracing the stress gpu scene at 1280x720, NVIDIA GeForce RTX 4070 SUPER (compute, Blendity BVH): 122.9 samples/s, the card busy 99.8 % (1034.1 of 1035.9 ms) inside its submissions (busy + wait).
- Path tracing the stress gpu scene at 1280x720, NVIDIA GeForce RTX 4070 SUPER (ray tracing hardware): 821.0 samples/s, the card busy 99.5 % (149.6 of 150.5 ms) inside its submissions (busy + wait).
- F12 of the default scene from the editor's frame loop (40 ms slices, headless): the card busy 21 % (256 samples of the default scene in 0.4 s on GPU Compute with both cards, their busy summed) of the render's wall time - the idle time is between submissions (uploads, merges, the UI), which tasks 0160-0162 remove.

### After task 0160 (a GPU view in one submission, ADR 0051)
- Moving an object with the views on the GPU (stress editor_render, the RTX 4070 SUPER): the GPU path a frame 3.70 ms, was 4.09 ms; the card's own work 0.29 ms (8 % of the path, was 7 %); the copies out and the fence wait 0.52 ms, where the read-back was its own submission of 0.85 ms.
- The frame's view count and the picture are unchanged (33 views on the card over the row, 0 on the CPU).

### After task 0161 (the cards work between frames, ADR 0052)
- Path tracing the stress gpu scene at 1280x720, NVIDIA GeForce RTX 4070 SUPER (compute, Blendity BVH): 122.1 samples/s (was 122.9); the card busy 100.0 % (1037.6 of 1037.6 ms) inside its submissions (was 99.8 % (1034.1 of 1035.9 ms)).
- Path tracing the stress gpu scene at 1280x720, NVIDIA GeForce RTX 4070 SUPER (ray tracing hardware): 799.9 samples/s (was 821.0); the card busy 100.0 % (149.9 of 149.9 ms) inside its submissions (was 99.5 % (149.6 of 150.5 ms)).
- Path tracing the stress gpu scene at 1280x720, NVIDIA GeForce RTX 3060 Ti (compute, Blendity BVH): 62.0 samples/s (was 62.9); the card busy 100.0 % (2050.8 of 2051.0 ms) inside its submissions (was 99.8 % (2022.9 of 2026.2 ms)).
- Path tracing the stress gpu scene at 1280x720, NVIDIA GeForce RTX 3060 Ti (ray tracing hardware): 402.7 samples/s (was 411.8); the card busy 100.0 % (304.2 of 304.2 ms) inside its submissions (was 99.6 % (302.8 of 303.9 ms)).
- Path tracing the stress gpu scene at 1280x720, All GPUs: 1020.9 samples/s (was 1043.5); the card busy 100.0 % (218.8 of 218.9 ms) inside its submissions (was 99.2 % (221.8 of 223.7 ms)).
- Path tracing the stress gpu scene at 1280x720, CPU + all GPUs: 1081.7 samples/s (was 1079.8); the card busy 98.9 % (200.1 of 202.4 ms) inside its submissions (was 99.1 % (205.1 of 207.1 ms)).
- F12 of the default scene from the editor's frame loop (headless, GPU Compute with both cards): the cards busy 49 % of the render's wall time, was 41-43 % (82-85 % with the two cards' busy summed, as task 0159 reported it); 2048 samples in 0.6 s, was 0.7 s.

### After task 0162 (incremental scene uploads)
- NVIDIA GeForce RTX 4070 SUPER (compute, Blendity BVH): a whole upload of the stress gpu scene (400 spheres, the checker floor, their textures) 11.4 ms in 1 submissions; one object moved 4.9 ms in 1; one material edited 4.7 ms in 1.
- NVIDIA GeForce RTX 4070 SUPER (ray tracing hardware): a whole upload of the stress gpu scene (400 spheres, the checker floor, their textures) 14.0 ms in 5 submissions; one object moved 6.1 ms in 3; one material edited 4.9 ms in 1.
- NVIDIA GeForce RTX 3060 Ti (compute, Blendity BVH): a whole upload of the stress gpu scene (400 spheres, the checker floor, their textures) 11.1 ms in 1 submissions; one object moved 5.2 ms in 1; one material edited 5.2 ms in 1.
- NVIDIA GeForce RTX 3060 Ti (ray tracing hardware): a whole upload of the stress gpu scene (400 spheres, the checker floor, their textures) 14.5 ms in 5 submissions; one object moved 6.3 ms in 3; one material edited 4.3 ms in 1.
- Before this round a whole upload was a submission a buffer (13) plus one an acceleration structure, and every build sent the whole scene.

### After task 0165 (Edit Mode operators without the wasted work, ADR 0053)
- The stress row "An operator: extrude three faces" with the views on the CPU: 48.9 ms a frame, was 130.6 (the operator itself 7.8 ms, mesh copies in the frame 1.0 of 3.4 ms; the frame after 2.2 ms, was 2.2).
- The stress row "An operator: extrude three faces" with the views on the GPU: 48.5 ms a frame, was 115.3 (the operator itself 7.3 ms, mesh copies in the frame 1.0 of 3.4 ms; the frame after 2.0 ms, was 2.1).
- The probe before this task (the task doc): the command alone 60 ms (Auto Smooth's count 23 ms twice, three copies 10.5 ms), the frame after it 38 ms; after: the command 6.9 ms with one copy of 3.5 ms, the frame after unchanged (the render meshes rebuilt 13.5 ms, the shadow map and the views). Blender 5.2.2's row: 32.6 ms (PERFORMANCE.md Pass 13).

### After task 0166 (a selection changes the selection, not the mesh)
- The stress row "A selection operator after the undo (Select More)" with the views on the CPU: 15.4 ms a frame, was 32.2 (mesh copies in the frame 0.0; the frame after 1.7 ms).
- The stress row "A selection operator after the undo (Select More)" with the views on the GPU: 7.9 ms a frame, was 32.5 (mesh copies in the frame 0.0; the frame after 1.6 ms).
- Blender 5.2.2's row: 15.5 ms (PERFORMANCE.md Pass 13). The probe before this task: a plain selection change's frame 9 ms (the 3D layer about 3 ms, the cage overlay 4 ms), Select More's command 8 ms (the adjacency built per call), its frame after an undo a mesh copy, two in-place render-mesh updates, the shadow map and the Game view drawn again.

### After task 0167 (undo measured honestly; it gives back Edit Mode's selection)
- The stress rows with the views on the CPU: "Undo of an extrude" 27.7 ms a frame (the frame after 2.0), "Redo of it" 21.0 ms (the frame after 1.9); the old row "Undo after it" - three different undos averaged - was 25.5 ms with the frame after 15.3.
- The stress rows with the views on the GPU: "Undo of an extrude" 11.0 ms a frame (the frame after 1.7), "Redo of it" 10.8 ms (the frame after 1.8); the old row "Undo after it" - three different undos averaged - was 11.6 ms with the frame after 7.5.
- The probe before this task (task 0165's): one undo's frame 12.5 ms on the CPU - the Scene view 7.9 ms, the shadow map 3.9, the Game view 3.4 - with `undo` itself 0.1 ms. Blender 5.2.2's row: 16.4 ms (PERFORMANCE.md Pass 13).

### After task 0168 (strands as XPBD rods)
- 100 spring chains of 3 bones, ms a frame (stress physics): 0.366 plain, 0.454 with collision, 0.559 with separation too; was 0.548, 0.485, 0.730.
- 100 spring chains of 10 bones, ms a frame (stress physics): 1.445 plain, 1.752 with collision, 2.276 with separation too; was 2.020, 2.175, 2.862.
- 100 spring chains of AutoPhysics clip (100 frames), ms a frame (stress physics): solved plain, passes with collision, steps with separation too; was solved, passes, steps.
- 100 spring chains of a jump, ms a frame (stress physics): yes plain, 5 with collision, 4230 with separation too; was yes, 5, 4230.
- 100 spring chains of a run, ms a frame (stress physics): yes plain, 5 with collision, 8040 with separation too; was yes, 5, 8040.

### After task 0170 (the OptiX device, opt-in)
- The stress gpu_optix scene (1920x1080, 256 icospheres and a floor, a sun, 4 bounces, 64 samples, each backend's best of two runs, a quiet machine):
  - NVIDIA GeForce RTX 4070 SUPER - GPU Compute: 568.5 samples a second (1.76 ms a sample), its upload 406.4 ms.
  - NVIDIA GeForce RTX 4070 SUPER - OptiX: 182.9 samples a second (5.47 ms a sample), its upload 352.6 ms, 0.32x GPU Compute's, the pictures 0.00000 apart.
  - NVIDIA GeForce RTX 3060 Ti - GPU Compute: 351.8 samples a second (2.84 ms a sample), its upload 206.5 ms.
  - NVIDIA GeForce RTX 3060 Ti - OptiX: 70.1 samples a second (14.28 ms a sample), its upload 12922.0 ms, 0.20x GPU Compute's, the pictures 0.00000 apart.
- Before the inlining and the register limit: 0.09x on both cards; the first open of a card compiles the 3.6 MB PTX in about 20 s without the driver's cache.

### After task 0185, round 3 (entering Edit Mode)
- The stress row "Entering Edit Mode on the 50k-face mesh, its caches cold" with the views on the CPU: 18.0-18.4 ms a
  frame, was 23.0-24.1 after round 2 (24.5 in the table); Blender 5.2.2's row 18.1 ms. The Game view no longer draws
  again (0.2 ms, was 5.3): the scene's render hash leaves Edit Mode to the Scene view's key.
- The pass's three rows after it: undo of the extrude about 21.0 ms (15.7 Blender), extrude 40.1-41.5 (31.7), Edit
  Mode entry 18.0-18.4 (18.1).

### After task 0185, round 2 (extrude three faces)
- The stress row "An operator: extrude three faces" with the views on the CPU: 41.5 ms a frame (40.2-42.6 over seven
  runs), was 47.5 the same day (48.2 in the table); Blender 5.2.2's row 31.7 ms. The target was half the gap (40.0):
  41 % closed.
- Its parts: the operator 3.3 ms, was 7.1 (its copy 0.5, was 3.3: the caches no longer copied; Auto Fuse's check about
  0.5, was 3); the two render-mesh builds 9.1-10.3 ms, was 11.2 (the triangles and corner table shared, smooth normals on
  every thread); the edge table 0.4 ms, was 1.4.
- Edit Mode entry, caches cold: 23.0-24.0 ms, was 26.3-26.9. With the views on the GPU, extrude 38.1-39.8 ms (was
  41.1-43.1).

### After task 0185, round 1 (undo of an extrude)
- The stress row "Undo of an extrude" with the views on the CPU: 21.2 ms a frame (21.0-21.5 over five runs), was 25.9;
  Blender 5.2.2's row 15.7 ms. The target was half the gap (20.7): 45 % closed from the table's 25.7.
- Its parts before: the restore 0.3 ms, the Scene view 17.6 (the cage overlay 7.2, the shadow map 4.0 inside it), the
  Game view 4.6, the UI 2.6. After: the shadow map isn't drawn (its key no longer holds material addresses, which an
  undo's restored copies changed), the Scene view 12.9-13.8.
- With the views on the GPU: 13.1-14.2 ms, unchanged. Edit Mode entry, extrude and Select More unchanged within noise.

## Pass 12: Edit Mode's frames that aren't drags, compared with Blender (tasks 0107-0110)

The user asked to "look for performance gains in edit mode; compare to how blender implements their edit mode", and
chose entering Edit Mode as the scope. Numbers are `--laptop --quality low --only editor_render` on a quiet machine.

**Measured first (task 0107).** Pass 11 made drags cheap; the frames that aren't drags had never been timed. On the
50k-face sphere the overlap check was most of every stall, and the serial full build of the render mesh came next.

**The overlap check (task 0108, ADR 0040).** Blender has no check running all the time (Merge by Distance is an
operator); Blendity keeps its rings and makes them cheap the way Blender makes big meshes cheap: don't redo work
(`BMPartialUpdate`'s idea), then thread what is left.
- Answers kept by content: an undo, a redo, re-entering and a selection's copy take them at once.
- The full check on every thread, the old one's pairs exactly: 315-575 ms -> 21-24 ms on 50k faces.
- A drag's release re-checks only the moved vertices and the edges at them.
- Past 200,000 vertices, a worker; never rings for older geometry.

| Laptop setting, 50k-face sphere, ms | CPU before | 0108 | 0109 | GPU before | 0108 | 0109 |
|---|---|---|---|---|---|---|
| Entering Edit Mode, caches cold | 421 | 80 | 39 | 360 | 70 | 20 |
| of it the overlap check on the main thread | 360 | 24 | 0.5 | 308 | 23 | 0.6 |
| of it the render mesh's full build | 37 | 33 | 5.4 | 33 | 32 | 5.7 |
| Entering again, nothing changed | 24 | 21 | 32 | 11 | 5 | 6 |
| Extrude three faces | 466 | 179 | 118 | 487 | 163 | 115 |
| Undo after it | 337 | 27 | 38 | 334 | 23 | 30 |
| Select More after the undo | 208 | 56 | 68 | 213 | 55 | 62 |

**Entering Edit Mode in about one frame (task 0109).** The full build of a render cache runs on every thread, the same
to the bit as the serial one (Blender threads its tessellation and draw extraction): 33 -> 5.4 ms for the 50k-face
flat cache on the laptop setting. A full overlap check predicted past about a frame goes to the worker, so the
entering frame does none on the main thread. With the views on the CPU the entry now costs about one CPU-view frame.

**Targets (task 0110).**
- No overlap-check stall on a 50k-face mesh: met. Its main-thread time is 0.2-0.6 ms in every row (the content key
  and handing the work to the worker); the full check, when it runs there, is 21-24 ms.
- Entering Edit Mode in about one frame, under 30 ms on the laptop setting: met with the views on the GPU (20 ms);
  with the views on the CPU 39 ms, about one CPU-view frame (entering again with nothing changed costs 32 ms).
- The overlap results identical to before: the fast, local and worker paths are tested against the old check, and
  the render mesh's threaded build against the serial one, bit for bit.

**What it cost.** The worker can show the rings a frame or two after an edit on a mesh past a frame's check (the
panel says Checking..., never rings for older geometry). The overlap index keeps the last check's grids, about
40 bytes a vertex. The serial render-mesh build and the old overlap check stay in the code as the tests' references.

**Blender's mechanisms, adopted and left.**

| Blender | In Blendity |
|---|---|
| Partial updates during transform (`BMPartialUpdate`) | Pass 11 (task 0099); the overlap check's local re-check after a drag (0108) |
| Threaded tessellation and draw extraction | The render mesh's full build (0109); the overlap check (0108) |
| No always-on overlap check (Merge by Distance on demand) | Blendity keeps its rings, reused by content and moved off the main thread past a frame (0108, 0109) |
| Selection updates only small flag buffers | Left: a selection still draws the Scene view again (Select More: 55-68 ms) |
| Edit Mode elements picked from an id buffer on the GPU (`DRW_select_buffer`) | Left: objects are picked from an id buffer, but Edit Mode elements by projecting them and casting rays on the CPU |
| Operators rebuild what they touched | Left: an extrude copies and rebuilds the mesh (115-118 ms, most of it the operator) |
| Chunk-deduplicated undo (`BLI_array_store`) | Left: undo steps share meshes by pointer, whole |

**Next candidates.** The operators' own cost (the extrude's ~95 ms beyond its builds), selection that doesn't draw
the view again, GPU picking of Edit Mode elements, and the face-dot and n-gon modes on big meshes.

## Pass 11: real scenes on the GPU, big meshes in Edit Mode, the CPU fallback, path-traced renders (tasks 0098-0106)

The user asked "What should be more optimization gains?" and chose all four areas. Numbers are
`--laptop --quality low --only editor_render`, two runs on a quiet machine.

**Pass 11 in one table** (task 0106; laptop setting, ms a frame; the GPU is an RTX 4070 SUPER):

| | Before pass 11 | After | Tasks |
|---|---|---|---|
| 50k-face Edit Mode drag, views on the GPU | 25 | 11.5-12.3 | 0099, 0100 |
| 50k-face Edit Mode drag, views on the CPU | 45 | 20.9-21.5 | 0099, 0103, 0104 |
| A textured scene, Gradient world, views on the GPU | all on the CPU (18.0) | 10.4 | 0101 |
| The same with a Sky world | all on the CPU (22.1) | 9.9 | 0101, 0102 |
| Toon materials and outlines | on the CPU | on the card | 0102 |
| GPU Compute, samples a second (gpu_optix scene, 4070 SUPER) | 538-574 | 592-611 | 0105 |

- **Met:** the 50k-face drag's target (12-15 ms on the GPU path; 60+ fps); textured scenes and the default Sky on the
  card; the CPU fallback's drags (ADR 0026's 30 fps target for big Edit Mode drags, now about 30 ms at the laptop's
  sustained clock).
- **Smaller than hoped:** GPU Compute's dispatch batching (+2-10 %); OptiX stays 1.6-2.1x ahead, so a full OptiX
  device is the user's call (ADR 0037's note).
- **Costs:** the Scene view on the card draws at full size (Play about 1 ms dearer); vertices on the card are 48 bytes;
  a mesh with several materials or a normal map sends the whole mesh during a drag.
- **Still on the CPU:** realtime GI, probes and lightmaps, axis and see-through materials (area lights and cutouts on the card since task 0163), live
  procedural textures, camera filters.
- **Next candidates:** realtime GI and probes on the card (the last big reason a view falls back); area lights (done, task 0163);
  route (B) of ADR 0036 (the views straight to a swapchain: spike 2 read back a 1080p view in 2.7-5.7 ms, a swapchain
  showed it in 0.5-2.2); the cage's
  overlay drawing for the CPU path (still 4 ms of a CPU drag); an OptiX device if the user wants one.

**Measured first (task 0098):**
- A textured scene with a Sky world, the views set to the GPU: all 33 views drew on the CPU ("a Sky or HDRI world").
  The world goes to the card first (task 0102), then textures (task 0101).
- The 50k-face Edit Mode drag on the GPU is now broken down: mesh writes, the render mesh moved in place, draw items
  (the cage), the GPU path's time a frame and the bytes sent to the card.

**Edit Mode drags work out only what moved (task 0099):**

| The 50k-face Move gizmo drag, a frame | Pass 10 | Now |
|---|---|---|
| Views on the CPU | 45 ms | 28.3 / 28.4 ms |
| Views on the GPU | 25 ms | 15.1 / 14.3 ms |
| Render meshes moved in place (both caches), CPU path | about 6.8 ms | 1.76 / 1.64 ms |
| The same, GPU path | about 6.8 ms | 1.24 / 1.13 ms |
| Sent to the card | every vertex and index of each drawn cache | under 1 KB |
| The GPU path (send, render, read back) | 7.0-7.3 ms | 5.0 ms |

The in-place update used to visit the whole mesh: every corner to find what moved, every face and corner normal,
every corner written back. Now each step works on the moved faces and the vertices around them. A `NormalState` kept
per render cache holds the face and corner normals of the last pass, and each sum runs in the full pass's order, so
the result is the same to the bit (tested on 7 kinds of mesh, on Windows, Linux and under the sanitizers). The card
gets only the changed vertex ranges and the re-split triangles. What is left in the GPU drag is mostly the cage
overlay, drawn on the CPU (task 0100 moves it to the GPU).

**The Edit Mode cage on the GPU (task 0100):**

| Laptop setting, views on the GPU | Before | Now |
|---|---|---|
| The 50k-face Move gizmo drag | 14.3 ms | 11.5 / 12.3 ms |
| ... of it the CPU's overlays | 4.3 ms (the cage prepared 1.6, drawn 2.9) | 0.5 ms |
| Moving an object | 3.9 ms | 3.9 / 4.2 ms |
| Playing | 6.7 ms | 7.5 / 8.1 ms |

- The card draws the cage's 100,000 edges and 50,000 vertex dots into the picture before the read-back, with the
  CPU's own line and dot rules. Its vertices and edge colours stay on the card: a drag frame sends the moved vertices
  (16 bytes for one), and the edge colours are worked out again only when the selection or topology changes.
- Each small upload used to wait for the card on its own (three round trips a drag frame); they now go in front of
  the frame's own submission.
- The Scene view on the card draws at full size: sharper on the laptop setting, and the overlays sit on a full-size
  picture. Playing costs 0.8-1.4 ms more for it (a bigger read-back).

**Textures on the GPU (task 0101, ADR 0038):**

| Laptop setting, moving an object | Views on the CPU | Views on the GPU |
|---|---|---|
| The editor scene, a Checker on the 200 icospheres, Gradient world | 18.0 ms | 10.4 ms (all 33 views on the card; before: all on the CPU) |

- The scene still holds the 50k-face sphere of the Edit Mode rows in both, so these are heavier than the plain
  scene's rows.
- The card samples textures the CPU's way, in its shaders, from the CPU's own mip chain (ADR 0038): storage buffers,
  four texels per level per map, not the texture units. A 1080p G-buffer of textured objects took under 1 ms of GPU
  time here.
- Every vertex sent to the card is now 48 bytes, not 24 (UVs and tangents): a mesh takes twice the card's memory
  and a whole upload twice the bytes. A mesh with several materials is grouped by material on the card, so its Edit
  Mode drag sends the whole mesh rather than the moved ranges.

**Sky / HDRI worlds and toon on the GPU (task 0102):**

| Laptop setting, moving an object | Before | Now |
|---|---|---|
| The textured editor scene with a Sky world, views set to the GPU | 22.1 ms (all 33 views fell back to the CPU) | 9.9 ms (all on the card) |

- The world's map is one more texture on the card (a Sky's 512 x 256 float map with its mips); its diffuse light is
  nine numbers worked out once on the CPU. A Sky world costs the card a texture read per background pixel and per
  reflection.
- A Sky's map is made anew when its sun changes: the card lets the old one go at once.

**GPU Compute: several samples a dispatch (task 0105):**

| `--only gpu_optix`, samples a second (two runs) | Before | After | OptiX |
|---|---|---|---|
| RTX 4070 SUPER, GPU Compute | 538 / 574 | 592 / 611 | 993 / 1000 (1.62x / 1.69x) |
| RTX 3060 Ti, GPU Compute | 279 / 281 | 284 / 286 | 593 / 602 (2.07x / 2.12x) |

- The kernel traces up to 8 samples a dispatch, summed in registers; the accumulation and the denoiser's planes are
  read and written once for them instead of once a sample. The picture is the same: eleven samples in one call equal
  eleven one-sample calls to 2e-7.
- The gain is small, and partly the machine: the "before" runs were taken while the Linux checks ran in WSL. The memory
  traffic was a smaller share of a sample than the estimate (about 200 MB a sample at
  1080p) suggested. The scheduler's sample counts are rarely multiples of 8; the last dispatch of a call takes the
  remainder.
- OptiX stays over 1.5x on both cards (ADR 0037's note): a full OptiX device is the user's call.

**The other views catch up on release, and cheaper CPU frames while moving (tasks 0103, 0104, ADR 0039):**

| Laptop setting, views on the CPU | Before | Now |
|---|---|---|
| The 50k-face Edit Mode drag, Move gizmo | 28.3 ms | 21.5 ms |
| ... the Game view | 8.6 ms | 0.2 ms (it keeps its picture; it draws on release) |
| ... the shadow map | 3.5 ms | 2.3 ms (half size, 2 x 2 filter, while moving) |
| The same drag with G | 27.8 ms | 20.9 ms |

- Only a drag or navigation in the Scene view itself counts as moving: a click in the Hierarchy or a slider held in
  the Inspector holds no view and makes nothing cheaper.
- The release frame draws the Scene view again (exactly) and the held views once.
- The shadow cache holds two maps; a drag's first half-size map can push out one of the exact ones, which the release
  then renders again.
- Rows that move an object from code (no mouse drag) are unchanged.

## OptiX against GPU Compute (task 0097, ADR 0037)

`blendity_stress --only gpu_optix` (1920x1080, 256 icospheres and a floor, Lambert-like materials, 64 samples, 4
bounces), samples a second, two runs:

| Card | GPU Compute (Vulkan, RT cores) | OptiX | OptiX vs GPU Compute |
|---|---|---|---|
| RTX 4070 SUPER | 550.7 / 593.1 | 1040.6 / 1058.5 | 1.89x / 1.78x |
| RTX 3060 Ti | 285.8 / 286.7 | 593.5 / 588.8 | 2.08x / 2.05x |

Both include bringing the picture back. The pictures agree in mean brightness (100.0 %). Scene builds take 7-15 ms
on OptiX, against 182-252 ms for GPU Compute, whose CPU-side flattening and upload are counted.

What makes the OptiX kernel cheaper per sample, besides OptiX:
- **Shading:** it is Lambert with flat normals. There are no textures or mesh lights, no GGX, a sharp sun, and no
  smooth-normal interpolation.
- **Memory traffic:** GPU Compute reads and writes its accumulation and its denoiser passes (albedo, normal, depth)
  for every sample, about 200 MB a sample at 1080p, and runs a dispatch per sample. OptiX adds 8 samples in registers
  and writes once per launch.
- **The other way:** OptiX traces more rays. It has no Russian roulette, where GPU Compute's stops most paths after
  the third bounce.

So these numbers are the most OptiX could gain. A full port, with the same shading and passes, would gain less.

## The views on the GPU (task 0096, ADR 0036)

`blendity_stress --laptop --quality low --only editor_render`, rows with Viewport Device GPU (this machine's RTX 4070
SUPER) beside the CPU's:

| Laptop setting (`--laptop --quality low`), ms a frame, two runs | CPU | GPU (RTX 4070 SUPER) |
|---|---|---|
| moving an object | 16.63-16.85 | 4.05-4.10 |
| playing | 20.58-22.07 | 5.61-6.78 |
| Edit Mode: Move-gizmo drag, 50k faces | 43.68-46.57 | 24.68-25.05 |

- **The views' cost goes:** a moved object's three views take 2.6-3.7 ms a frame in the GPU path, rendering and
  reading back included. A view the GPU draws renders its own shadow map; the CPU only fits its frame.
- **What is left is the CPU's:** the UI, the overlays, the draw items and the shadow map's fit.
- **What is left of the Edit Mode drag (25 ms):**
  - the render mesh moved in place (about 6.8 ms);
  - the cage overlays (6.5 ms);
  - the draw items;
  - the sphere's caches sent to the card (the in-place update sends every vertex).

  Next: send only the moved vertices, and draw the cage on the GPU (route (B)).

## A GPU view, spike 2 (task 0095, ADR 0013 amended)

`blendity_stress --only gpu_raster`, 1080p, the editor scene's content, two runs:

| | CPU, one 1080p view (32 threads) | RTX 4070 SUPER | RTX 3060 Ti |
|---|---|---|---|
| GPU work: shadow / G-buffer / lighting | - | 0.05 / 0.15 / 0.05 ms | 0.08-0.09 / 0.21-0.24 / 0.09-0.10 ms |
| rendered, waited for | 14.33-14.56 ms | 0.37 ms | 0.50-0.57 ms |
| (A) plus colour, depth and ids read back | - | 2.67-2.70 ms (0.18-0.19x) | 5.71-5.78 ms (0.40x) |
| a moved object / a 50k-face drag, (A) | 14.3-14.6 ms | 2.62-2.64 / 2.78-2.79 ms | 5.64-5.68 / 6.06-6.10 ms |
| (B) rendered and shown in a window (the UI's changed rows up) | 16.52-16.77 ms (drawn, its rows presented) | 0.52 ms (0.03x) | 2.22 ms (0.13x) |
| picture vs the CPU's (1.33 M covered pixels away from edges) | - | mean 0.32 / 255, 99.8 % within 3 / 255, ids 100 % | the same |

Task 0015's no-go measured a path tracer standing in for a view. Drawing triangles costs the GPU under half a
millisecond. What is left of (A) is reading back 24 MB a frame, and (B) skips even that. The CPU's view on the laptop
setting is 40.1 ms raw.

- **Where the comparison is harder on the GPU than a viewport would be:** the GPU draws its shadow map every frame (the
  CPU's is cached). (A) reads back colour, depth and ids every frame, where a viewport would read ids only on a click.
- **Where it is easier:** (B)'s timing ends at the GPU's copies. The system's own work after the present (the
  compositor's blit, and a copy to the display's card for the RTX 3060 Ti) isn't timed, where the CPU's GDI copy is.
  Even three times 2.2 ms stays under the bar.

## The denoiser on the GPU (task 0094)

`blendity_stress --only pathtracer`, the denoiser table (this machine: 16-core Ryzen 9 5900XT, RTX 4070 SUPER), ms a
frame:

| Resolution | A-Trous | OpenImageDenoise, CPU (before) | CPU (after) | GPU (CUDA) |
|---|---|---|---|---|
| 640 x 360 | 31.9 | 70.8 | 51.9 | 5.1 |
| 1280 x 720 | 112.3 | 240.6 | 207.8 | 19.5 |
| 1920 x 1080 | 251.0 | 580.9 | 463.4 | 43.1 |

- **The filter is kept between frames** of one size, as Cycles keeps its denoiser: a new filter loads its weights and
  plans its work again (CPU 580.9 → 463.4 ms at 1080p).
- **A GPU's images live in its own memory.** OIDN's default on CUDA is managed memory, which Windows pages across the
  bus while the network reads it: 220 ms for the filter alone at 1080p, whatever the quality setting, against 15 ms in
  device memory.
- **The images are prepared in parallel** (20 ms on one thread at 1080p).
- **Opening the GPU** the first time costs 92-139 ms, once.

Honest limits: the laptop's Iris Xe isn't supported by OIDN's GPU modules (SYCL needs Intel Arc), so it denoises on
the CPU. The images still go up and come back through the host each frame. Sharing Vulkan's memory with CUDA would
skip that, but it is about 10 of the 43 ms.

## Pass 10: viewport frame rate and big meshes in Edit Mode (tasks 0083-0092)

**Summary** (task 0093). `editor_render` on the laptop setting, ms a frame, raw (x 1.4 for the laptop):

| Frame | Before the pass | After 0092 | On the laptop (x 1.4) |
|---|---|---|---|
| idle | 0.76 | 0.77 | 1.1 |
| orbiting the Scene view | 9.36 | 8.04 | 11.3 (88 fps) |
| moving an object | 19.53 | 16.12 | 22.6 (44 fps) |
| editing a material colour | 17.96 | 15.66 | 21.9 (46 fps) |
| playing | 16.97 | 14.70 | 20.6 (49 fps) |
| Edit Mode: Move-gizmo drag, 50k faces | 97.75 | 33.09 | 46.3 (22 fps) |
| Edit Mode: G, 50k faces | 100.20 | 31.32 | 43.8 (23 fps) |

Pacing at a 60 fps cap with 13 ms frames: 30.6 → 16.6 ms between frames (95 % within 32.0 → 16.7); a present when
nothing changed 2.42 → 0.07 ms.

What the plan's targets came to:
- **ADR 0026's laptop targets** (60 fps orbiting, 30 fps editing on Low): met - orbiting 88 fps, editing 44-49 fps.
- **The plan's stretch, 60 fps while moving, editing materials and playing:** missed (44-49 fps on the
  laptop). What is left of a moved-object frame: the Scene view 7.8 ms (its shading 3.8, sky 0.5), the Game view
  6.3, the Camera Preview 1.3, the UI 0.8, the shadow map 0.5.
- **Edit Mode drags on 50k faces, 30 fps:** missed (22-23 fps on the laptop, from 7). What is left: the Scene view
  drawing the 50k-face mesh flat with its cage (19.2 ms, the cage 4.7), the Game view (11.2 ms), the render meshes
  moved in place (5-7 ms, inside the views' gathering of draw items), the shadow map (3.7 ms), the UI (2.7 ms).
- Pictures: the same throughout; the 8-wide shader (0091) the same on screen, its colours before display within
  1.5e-5. Verify mode stayed at 0 stale pictures in every task.

Honest negatives: the Realtime GI drag in Automatic mode (71 ms, the lighting update itself); the 8-wide shader's
gain is held back by the per-pixel shadow lookup and end; 0092 saved 0.07 ms. Not done: reusing the sky between
frames (it would change background pixels slightly), BVH face picking and snapping (not seen in the drag's numbers).

The laptop setting (`blendity_stress --laptop --quality low --only editor_render`, and `--only present`, run on the
development machine on 2026-10-15; raw times, multiply by 1.4 for the laptop's clock). `editor_render` rows, ms per
frame:

| Frame | Before (task 0083) |
|---|---|
| idle | 0.76 |
| orbiting the Scene view | 9.36 |
| moving an object | 19.53 |
| editing a material colour | 17.96 |
| playing | 16.97 |
| Edit Mode: Move-gizmo drag of a vertex, 50k faces | 97.75 |
| Edit Mode: G, 50k faces | 100.20 |

Where the gizmo drag goes, per frame: two render meshes built from scratch (38.6 ms: the Scene view's flat cache and
the Game view's smooth one), the drag's writes 24.5 ms (`repair_moved_rings` scans every face), the shadow map 7.5 ms
(the big mesh casts), the Edit Mode overlay 8.7 ms, one edge table 1.1 ms. G adds a whole-mesh copy (2.7 ms) a frame.

`present` (a real window, 2560 x 1369 at this desktop's scale): 2.40 ms a present on average, 9.34 ms at the 95th
percentile. **Pacing:** a 60 fps cap with 13 ms frames (present included) gave 30.6 ms between frames (95 % within 32.0), with no input arriving: the loop's
waits are rounded up to Windows' 15.6 ms timer, so a frame that leaves less than a tick waits a whole one more.

**Task 0084** (`--only present`, same window):

| | Before | After |
|---|---|---|
| 60 fps cap, 13 ms frames: between frames (mean / 95 %) | 30.55 / 31.98 ms | 16.58 / 16.70 ms (`FramePacer` + a high-resolution timer) |
| the same, the high-resolution timer alone | - | 16.56 / 17.61 ms |
| presenting while a Scene-view-sized block of rows changes | 2.42 / 9.38 ms (all of it) | 0.68 / 0.70 ms (the changed bands, hashing included) |
| presenting when nothing changed | 2.42 / 9.38 ms | 0.07 / 0.08 ms |

The full present's long tail (9 ms at the 95th percentile) went with it: smaller copies don't wait as long on the
desktop compositor.

**Task 0085** (per-view waste): a moved-object frame's own setup around the rasterizer was measured first - draw
items 0.07 ms, scene hashes 0.03 ms (three) - so only what showed was changed: the sun's shadow map no longer clears
and writes an ids plane (0.68 → 0.48 ms a moved frame), and a view checking its voxel GI grid no longer allocates a
column pyramid to do it. Honest negative: the Realtime GI drag in Automatic mode stays at 71 ms; that is the
automatic lighting update itself (its Camera Preview and its UI-side update), not the grid.

**Task 0086** (ADR 0034): the render mesh follows a positions-only edit in place. The Move-gizmo drag on 50k faces:
98 → 69 ms a frame (two render meshes moved in place, 10.3 ms, instead of built, 38.6 ms; no edge table); G 100 → 67
ms. What is left of the drag: its writes, 25.8 ms (ring repair, task 0087), the shadow map 7.0 ms, the overlay 7.4 ms.

**Task 0087**: ring repair looked edges up in a map of the whole mesh it built every frame; per-vertex face lists kept
per topology replace it (the drag's writes 25.8 → 1.6 ms). G reuses its copy (one copy in about ten frames). During
any drag the overlap check and the lighting key wait. The Move-gizmo drag on 50k faces: **43 ms** a frame (98 before
the pass), G **42 ms**. What is left: the Scene view 24 ms (the 50k mesh's raster and shading, its Edit Mode overlay
7.5 ms), the Game view 16.5 ms, the render meshes moved in place 9 ms, the shadow map 6.9 ms.

**Task 0088**: a material that is the same everywhere but for the normal is evaluated once per triangle (the deferred
shader's setup), each pixel taking it with its own normal - bit for bit the same picture. The Scene view's shading on a
moved-object frame 5.12 → 4.53 ms, the Game view's 5.53 → 5.08. And the shadow map keys on a caster's shape (the same
for an edited mesh's flat and smooth caches), so a drag renders it once a frame, not twice. Laptop setting, ms a frame:

| Frame | Before the pass | After 0088 |
|---|---|---|
| moving an object | 19.53 | 17.23 |
| editing a material colour | 17.96 | 16.49 |
| playing | 16.97 | 15.53 |
| Edit Mode: Move-gizmo drag, 50k faces | 97.75 | 38.63 |
| Edit Mode: G, 50k faces | 100.20 | 37.01 |

**Task 0089**: the Edit Mode cage (100,000 edges and 50,000 dots of the 50k-face mesh) is placed in the world once per
vertex and recorded in parallel batches, in order: the overlays 7.4 → 4.5 ms a frame, the gizmo drag 38.6 → 35.4 ms,
G 37.0 → 34.4 ms.

**Task 0090**: an in-place update splits only the faces with a moved vertex into triangles again and works out face
normals in parallel (bit-identical): the two caches 9.1 → 6.7 ms a frame; the gizmo drag 35.4 → 33.7 ms, G 34.4 →
33.0 ms. Honest negative: at ×1.4 that is about 47 ms on the laptop, short of the plan's 33 ms; the rest is the Scene
view drawing the 50k-face mesh flat (19 ms, its overlays 4.5), the Game view (11 ms) and the shadow map (3.5 ms).

**Task 0091** (ADR 0035): a plain material's pixels are lit 8 at a time with AVX2 (the same displayed pixels; colours
before display within 1.5e-5). Back to back in one run, off / on: moving an object 17.18 / 16.31 ms a frame, the Scene
view's shading 4.45 / 3.86 ms (75,728 pixels lit 8 at a time). After it: moving an object 16.35 ms, editing a material
colour 15.82, playing 14.88, the gizmo drag 32.90. Honest negative: the shadow lookup and each pixel's end
(reflections, ambient: an `exp2` each) stay one pixel at a time, so the gain is a third of the lights' share, not more.

**Task 0092**: below full resolution the Game view and the Camera Preview no longer scale their depth and ids up to
full size (only the Scene view is picked in). Honest result: a moved-object frame 16.16 → 16.09 ms; the colour's
upscale is most of the cost and stays.

## Pass 9: the laptop minimum (task 0075, ADR 0026 amended)

The minimum became the user's HP Envy 13.3" 2-in-1: an i7-1165G7 (4 cores / 8 threads, 28 W), 8 GB shared with Iris
Xe, 1920 x 1080 at 150 %. This machine (a Ryzen 9 5900XT, 16 cores) emulates it with `blendity_stress --laptop`: 5
threads, because 4 cores' 8 threads do about the work of 5 full cores (pass 8's `--min-spec` gave 8 *full* cores), and
the times multiplied by 1.4 for the laptop's sustained clock. `editor_render` at Low, ms per frame:

| Frame | 8 full cores (pass 8 setup), now | `--laptop` raw | `--laptop` x 1.4 | Target |
|---|---|---|---|---|
| orbiting the Scene view | 6.5 | 9.3 | 13.0 | 16.7 (met) |
| moving an object | 13.5 | 18.6 | 26.0 | 33 (30 fps; 60 not met) |
| editing a material colour | 12.9 | 17.8 | 24.9 | 33 |
| playing | 11.4 | 16.3 | 22.8 | 33 |

- Pass 8's two frames over 16.7 ms on 8 full cores (a material edit at 19.8, Play at 17.6) are now under it (12.9 and
  11.4) after the later tasks' work.
- The Low tier's views read shadows with a 2 x 2 bilinear PCF (4 weighted taps) instead of 3 x 3: about 0.6 ms a frame
  at laptop thread counts (3-4 %); the edge is smooth but narrower (about one texel against three).
- On the laptop, 60 fps while editing would need the views below 67 %, which looks soft on a 13" screen. Low keeps 67 %
  and accepts 35-40 fps while dragging; orbiting and idle stay at 60.
- Iris Xe reports about half the RAM as its own; the path tracer's scene budget now takes a quarter of RAM on
  integrated GPUs, so an 8 GB laptop's editor keeps room.

## Pass 8: the minimum machine (task 0050, ADR 0026)

The user's minimum is a 4-core / 8-thread CPU at about 3 GHz with 8 GB of RAM and a GTX 1050 Ti. It is emulated here
with a thread ceiling for the whole process (`blendity_stress --threads 8`; TBB's `global_control`, which Embree,
OpenImageDenoise and OpenSubdiv share). The clock difference is not emulated, so the targets keep some headroom.
`editor_render` (1600 x 1000, Scene + Game views + Camera Preview, 200 icospheres, a sun with shadows), ms per
frame, the fastest of four runs:

| Frame | 32 threads before | 8 threads before | 8 threads after, High (100 %) | 8 threads after, Low | Target (Low) |
|---|---|---|---|---|---|
| idle | 1.27 | 1.01 | 0.78 | 0.80 | 2 |
| orbiting the Scene view | 7.40 | 17.92 | 14.37 | 7.06 | 12 |
| moving an object | 18.42 | 47.16 | 36.11 | 15.49 | 16.7 |
| editing a material colour | 18.19 | 48.12 | 36.58 | 19.81 | 16.7 (**not met**) |
| playing | - | 39.26 | 33.78 | 17.62 | 16.7 (**not met**) |

What it took, in the order the profile showed it:

- **Viewport Resolution Scale.** The views' 3D is drawn at 67 % on Low (85 % on Medium) and scaled up bilinearly.
  Depth and ids are scaled nearest, so picking and overlays stay exact.
- **Cached shadows.** The sun's map was drawn again on every change. Now the casters that haven't moved for a second
  keep a map of their own, and the moving ones are drawn over a copy of it: 3.8 ms became 0.9 ms a moved frame at
  1024. The frame is snapped, so a drag keeps it. A material colour no longer redraws the map at all: its key holds
  surface type and Cast Shadows, not the version.
- **The sky last.** The background was evaluated for every pixel and then mostly shaded over: 2 ms a view. It is
  now drawn after the opaque surfaces, only where none landed, and only every 4th pixel where the sky is smooth.
  Polynomial atan2 / asin (2e-6 rad) replaced the library calls in every sky lookup, which is also each pixel's
  reflection.
- **Per-pixel footprints** (task 0031's live textures) are computed only for materials that have a live texture.
- **Upscaling** the depth and id planes runs in parallel and with a column table: 1.66 ms became 0.45 ms.
- **Physics:** Jolt's pool is half of Blendity's threads instead of all but one (it had the machine twice over in
  Play).

Memory: the editor with 10,200 objects, two views and 30 undo steps peaks at **448 MB** (target under 3 GB). The
texture cache and undo now have byte budgets (a quarter and an eighth of RAM, each at most 2 GB).

The two frames still over 16.7 ms are a material edit and Play. Both render the Scene view, Game view and Camera
Preview, and are about 60 % deferred shading. The next step would be the shading itself (a cheaper shadow lookup
than 3 x 3 PCF on Low, SIMD across a tile).

### The GPU (task 0051)

| Device (stress `gpu`, 1280 x 720) | Samples/s | Longest submission (ms) |
|---|---|---|
| CPU, 8 threads | 6.5 | - |
| RTX 3060 Ti, compute kernel (a 1050 Ti's path, about 6 times faster than a 1050 Ti) | 60.9 | 98 |
| RTX 4070 SUPER, compute kernel | 115.5 | 106 |

Submissions used to take up to 64 samples at once: seconds on a slow card, past Windows' 2 s driver timeout.

## Pass 7: idle frames (task 0023)

Pass 6 left an idle frame at 2.1 ms and called it "almost all hash". A per-phase profile of 100 idle
frames in the same scene (2.03 ms each) said otherwise: the scene hash was about 0.3 ms of it (four
hashes: the Scene view's key, the Game view's, the Camera Preview's, the status bar's "Lighting out of
date"), and the rest was painting the UI. Same scene, same machine, Windows, release build:

| Frame (`editor_render`) | Before (ms) | After (ms) |
|---|---|---|
| Idle (nothing changed) | 1.98 | **1.27** |
| Mouse moving over the Hierarchy | 2.01 | **1.25** |
| Orbiting the Scene view | 8.49 | **7.40** |
| Moving an object | 20.99 | **18.42** |
| Editing a material colour | 19.22 | **18.19** |

| `editor_ui` | Before | After |
|---|---|---|
| Idle frame, 1,000 mesh objects | 1.48 ms | **1.11 ms** |
| Idle frame, 10,000 mesh objects | 4.82 ms | **2.74 ms** |
| Scene hash, 10,000 mesh objects | (not measured apart) | **0.46 ms** memoised, 0.56 from scratch |

### What was found
- **The hash's cost was the component lookups, not the mixing.** Each object ran about fifteen
  `get<T>()` loops a frame (a `dynamic_cast` per component per type), three of them inside the three
  `evaluated_key` calls. A `Component::render_role()` virtual call replaces them, the three keys come
  from one pass, and each object memoises the hash of its world matrix, flags and materials on a
  transform version (ADR 0015). The hash at 10,000 meshes is 0.46 ms; the dynamic parts (lights,
  probe volumes, modifiers) are still hashed every time, so the memo can't go stale on them.
- **Every icon was rasterized on every draw** from anti-aliased lines, triangles and circles, tens of
  microseconds each, and a frame draws dozens: the dock's tab bars alone cost 0.38 ms. An icon is now
  rasterized once per size into a coverage mask and blended through it (`ui::Context::draw_icon`).
- **2.5 million pixels of fills nobody saw:** the frame cleared the whole framebuffer, every window
  painted its whole content panel, and the Scene and Game views painted theirs again with their
  pictures. The frame now fills only the border strips around the dock area (the splitters are filled
  by the dock), and the dock paints no panel behind the two views.
- **The Project window listed folders from disk every frame** (`fs::list` per visible folder and once
  more per folder to know whether it has children): 0.32 ms. The listings are kept with the entries
  and refreshed every 2 s or on a change.
- **`loaded_material_assets()` copied and sorted the library every call**, twice a frame. It is
  rebuilt only when the library's entries change.
- **`Canvas::circle` walked the circle's whole bounding box** (4 r² square roots for a ring of about
  2 π r t pixels). It walks the ring's rows now.

### Task 0024: the render-frame waste
The spec's targets for the frames that really render (orbit ≤ 8.5, move ≤ 21, material edit ≤ 22,
play ≤ 13 ms) were already met by the painting fixes above. The waste it listed was removed anyway, and
measured as noise: one filter stack per camera instead of a `std::function` per pass per render, one
internal filter image per view instead of a shared one reallocated by every differently sized view, the
rasterizer's per-item scratch kept between flushes, a material's textures resolved once per flush
instead of a version check and an atomic read per pixel, and the sun's shadow casters copied only when
the map is rendered. The lesson: in these frames the time is the rendering itself (the Scene view's
raster at 5.9 ms of an orbit frame), not what surrounds it.

### Honest negatives (pass 7)
- **The idle frame is 1.3 ms, not the 1.0 the task asked for.** What is left is legitimate drawing:
  the Inspector (0.13 ms for a Camera), the Scene view's gizmo, view gizmo, icons, Camera Preview and
  Statistics overlay (0.4 ms together), the remaining panel fills, the Game view's blit. Going further
  means not redrawing the UI when nothing changed, which is a bigger change (and in the editor itself
  an idle frame is only drawn on input, a redraw request or a continuous-redraw reason).
- **The hasher's mixing stayed a byte at a time.** The lights' and the world's component hashes are
  part of `lightmap_scene_key`, saved with every bake; a new formula would have marked them all out of
  date. It is a few microseconds a frame.

## Pass 6: editor frames (task 0011)

`blendity_stress --only editor_render` draws the frames an editor spends its time on, in a working
scene:
- **Scene:** 200 icospheres, a floor, a sun with shadows, a 50k-face sphere.
- **Layout:** "2 by 3", so the Scene and Game views are both visible.
- **Camera Preview:** on (the Main Camera is selected).
- **Size:** 1600×1000, headless.

Before and after, Linux, dependency-free build, same machine:

| Frame | Before (ms) | After (ms) | What it renders now |
|---|---|---|---|
| Idle (nothing changed) | 47.3 | **2.1** | nothing: the three views are copied back |
| Mouse moving over the Hierarchy | 44.2 | **2.1** | nothing |
| Orbiting the Scene view | 43.6 | **9.9** | the Scene view; no shadow map |
| Moving an object | 45.1 | **24.7** | three views and one shadow map |
| Editing a material colour | 45.4 | **27.0** | three views and one shadow map |
| Playing | 32.5 | **14.8** | the Scene and Game views (the preview hides in Play) |

### What was found
- **The shadow map was never cached.** `docs/PERFORMANCE.md` and the stress note both said it was. It
  was rendered on every shaded render, up to three times a frame, at about 8 ms each. It is now kept
  per caster set, two entries (ADR 0009).
- **Any input re-rendered every visible view.** A mouse move over a panel, a caret blink or a tooltip
  timer was enough. A view now reuses its picture while a content hash of what it shows is unchanged
  (ADR 0009). A verify mode re-renders and compares, and the whole unit suite runs clean in it.
- **Clears were serial:** about 12 bytes a pixel on one thread. They now run as one parallel pass, and
  the visibility plane exists only for deferred shading.
- **Overlay lines and points were drawn one by one.** The grid alone is about 2,900 lines. They are
  now binned into 32-row bands drawn in parallel. Each pixel still sees them in order, so the picture
  is bit-identical. Overlays went from 1.15 to 0.77 ms in a normal frame, and from 17.5 to 12.4 ms with
  a 50k-face Edit Mode cage.
- **The idle cost with many objects is the scene hash:** 1.9 ms at 1,000 meshes and 5.1 ms at 10,000
  (`--only editor_ui`).
- **Edit Mode on a 50k-face mesh is still slow (about 280 ms a change).**
  - Rebuilding its render mesh costs 13–17 ms and its tangents 28–32 ms.
  - Most of the rest is the overlapping-vertex check. It runs when the mesh changes outside a drag (a
    real gizmo drag skips it).
  - A positions-only mesh update and a cheaper overlap check are the follow-up; they need an ADR
    because they change what a mesh version means (ADR 0003).

## Pass 5: Push/Pull on odd meshes

`blendity_stress --only pushpull` runs `meshops::push_pull` on 26 awkward meshes:
- **Shapes:** cylinders with 32- and 128-gon caps, a cone apex, UV and ico spheres, a torus, an L-shaped and a star-shaped (concave) prism, a non-planar face, a sheared box, a wedge, a subdivided cube, a cube with a tunnel, and a thin wall.
- **Broken or unusual topology:** an open quad and grid, a cube with inside-out normals, unwelded faces, collinear corners plus a sliver, and a non-manifold fin.
- **Scale and position:** cubes at 0.1 mm and 10 km, and one 200 km from the origin.

Every face is tried, plus random groups of 2 - 6 faces, the whole mesh and disconnected pairs. The distances run from 1e-9 to 1,000 x the mesh size, exactly at and around the hole and join limits, and include NaN and infinity, each with and without Ctrl (new face). Every result is checked for:
- bad indices, NaN and repeated corners;
- a closed mesh coming out open;
- volume moving the wrong way, or the solid turning inside out;
- new zero-area faces.

A second part drives the interactive operator in a headless editor: P, a mouse sweep through the snaps, then a click, Esc or a right-click. Undo or the cancel must restore the exact mesh.

| Round | Problems in ~27,000 operations | Fixed |
|---|---|---|
| First run | 7,088 | — |
| Non-finite distances refused | 3,344 fewer | NaN / inf filled the mesh with NaN |
| Neighbour-stretch cleanup kept shared corners | 347 open meshes → 0 | a T-junction where a stretched face dropped a corner its neighbour still used |
| Stop at the nearest geometry behind / in front | 704 inside-out → 64 | pushing a whole side past the far side inverted the box |
| Weld new vertices, cancel twin faces | 2,390 zero-area faces → 175 | hole cuts landing exactly on existing corners duplicated them |
| Ignore the region's own neighbours as "in front" | 48 collapses → 0 | a 5-face selection "joined" onto its own neighbour and vanished |
| Sweep the whole outline, not just corner rays | tunnel cases → 0 | a face over a tunnel was pushed straight through it |
| Corners slide along leaning neighbours | 80 inside-out → 0 | a wedge's slanted face pushed in sent walls out through the base |
| Precision-aware tolerances, relative Newell normals | 199 far-from-origin → 2 | 200 km from the origin floats step 2 cm; normals summed raw coordinates |
| Holes that leave slivers fall back to stopping | 46 → 0 | needle triangles from cuts on curved faces |
| **Now** | **2** | both on the cube 200 km from the origin (below) |

The interactive part: every Push/Pull on every mesh was undone or cancelled back to the exact mesh, at about 7 ms a frame (1000 x 700, headless).

### Honest negatives (pass 5)

- **Some selections are refused rather than guessed.** About 6% of the attempts are refused, almost all of them because the faces around the selection lean over it and no slide keeps every neighbour flat. Examples are a whole band of faces, or a group whose corners touch three or more unselected planes. Refusing beats a broken mesh, and the cursor shows the reason.
- **200 km from the origin** a 1 m cube is only about 50 float steps wide, and 2 of 26,620 results still came out open. Model near the origin, as in every float-based editor.
- `push_through` itself still leaves slivers on some curved meshes. Push/Pull doesn't show them, because it falls back to stopping at the far side, but Alt+P (Push Through on its own) can still produce them.

## Pass 4: GPU render devices (Vulkan)

`blendity_stress --only gpu` renders the same frame on every device: 400 textured spheres on a checker floor, with sun + sky, 4 bounces and 128 samples at 1280×720. The GPUs are an RTX 4070 SUPER and an RTX 3060 Ti in the same machine. A unit test checks that every device, and CPU + GPU together, matches the CPU render (mean within 3%, per-pixel difference under 6%). Two runs agreed within 1%.

| Device | samples/s | vs CPU |
|---|---|---|
| CPU (Embree, 32 threads) | 21.0 | 1.00× |
| RTX 4070 SUPER, compute shader (Blendity BVH) | 157 | 7.5× |
| RTX 4070 SUPER, ray tracing hardware | 1,150 | **55×** |
| RTX 3060 Ti, compute shader | 80.5 | 3.8× |
| RTX 3060 Ti, ray tracing hardware | 347 | 16.5× |
| Both GPUs | 1,268 | **60×** (samples split 96 : 32) |
| CPU + both GPUs | 1,070–1,160 | 51–55× (CPU takes 1–2 samples) |

### Efficiencies found and applied

- **Ray tracing hardware is 7.3× the software BVH** on the same GPU (`VK_KHR_ray_query`, one BLAS per unique mesh plus a TLAS). The software-BVH kernel stays for GPUs without RT cores.
- **Optimised SPIR-V, cached on disk.** An early build skipped shaderc's optimiser: the kernel compiled in 70 ms and seemed just as fast. That was only because the driver's shader cache was already warm. On a cold cache, NVIDIA's driver took **~105 s per GPU** to build the pipeline from unoptimised SPIR-V, so the first GPU render took 212 s. Optimised SPIR-V fixed two things:
  - The driver builds the pipeline in 2.7 s.
  - The software-BVH kernel runs **1.7× faster**, and the RT kernel 1.6×.

  shaderc's optimiser takes 6 s, so its output is cached in `~/.blendity/cache` (keyed by a hash of the source and options). The editor starts compiling in the background as soon as Device is set to GPU Compute, and each GPU builds its pipeline on its own thread. First GPU render on a new machine: **212 s → 9.3 s**. After an update: 3.4 s. After that: 0.2 s.
- **Multi-GPU went from slower than one GPU to faster** through four changes:
  - Guided self-scheduling batches replaced fixed batch sizes.
  - Buffers are merged only at the 100 ms display interval rather than after every batch.
  - Albedo and normal are read back only when the denoiser runs.
  - Readback moved into **host-cached** memory. Reading 15 MB from the default uncached host-visible memory took about 50 ms, a big share of a 100 ms frame.
- **The CPU stops claiming samples** once the GPUs would finish the remaining ones sooner, so a slow CPU sample no longer holds up the frame.

### Honest negatives (pass 4)

- **Adding the CPU to two RT GPUs is 9–16% slower** in this scene. One CPU sample takes 47 ms while a GPU sample takes under 1 ms, so the frame waits for the CPU's last sample. The CPU still helps alongside GPUs without ray tracing hardware, or a single slow GPU. As in Blender, it is a tick box, and off is the right choice with fast GPUs.
- **The second GPU adds only 10%**, not the 30% its standalone speed suggests. The whole 128-sample frame takes about 100 ms, so each batch's submit-and-wait and the final readback are a large fixed share. Overlapping batches across two command buffers is the next step.

## Pass 3: Blender's libraries and bare-metal optimisation

This pass linked 16 of Blender's prebuilt libraries (each optional, each compared with Blendity's own fallback in the stress suite). It then hand-optimised the hottest CPU paths with SIMD and by skipping work. Same-session A/B builds were used for the before/after numbers below, because background load on this machine drifts by ~20% between runs.

### Blender's libraries vs Blendity's own code

| Library (Blender uses it for) | Blendity's fallback | Result |
|---|---|---|
| **Embree** (Cycles CPU BVH) | two-level SAH BVH | **2.0–2.9× more rays/s** (64–95 vs 22–47 Mrays/s); BVH builds 1.2–2.3× faster |
| **OpenImageDenoise** (Cycles denoiser) | À-Trous wavelet filter | RMSE vs a 512-spp reference at 4 spp: noisy 0.096, À-Trous 0.073, **OIDN 0.046**. 2–2.3× slower (250 ms at 720p), so the viewport uses À-Trous while sampling and OIDN once converged |
| **oneTBB** (BLI_task) | thread pool | **6.5× cheaper dispatch** for 10,000 small `parallel_for` calls; streaming and imbalanced loops are even |
| **Eigen** sparse Cholesky (UV unwrap) | block-Jacobi CG | LSCM 1.2–1.8× faster on islands of 4k+ faces (slower on tiny ones); a 262k-face single island becomes practical (11 s) |
| **OpenSubdiv** (Subdivision Surface) | direct Catmull-Clark | Identical meshes, but **3–6× slower** here: OSD's topology refinement pays off on animated, re-evaluated meshes, not one-off subdivisions. Kept off by default |
| **OpenColorIO** (colour management) | built-in curves | AgX / Filmic / PBR Neutral baked into 97³ LUTs: 6.8 ms per 1080p frame vs 17 ms for the exact OCIO processor, 99% of pixels within 1/255 |
| **Manifold** (Boolean, Manifold solver) | none | Boolean modifier (exact volumes in the unit tests) |
| **meshoptimizer** | none | Decimate modifier |
| **Jolt** | O(n²) sphere physics | **13.9× faster at 2,000 bodies**; 5,000 bodies in 2.2 ms. Slower below ~200 bodies (fixed per-step overhead) |
| **libjpeg-turbo / libpng** | Blendity's decoders | 4K decode **3.2× / 1.8× faster**; PNG output 22 → 10 MB with adaptive filters + zlib |
| **Zstandard** (.blend compression) | none | Text scenes **51× smaller**, still loading at ~60 MB/s |
| **Open PGL** (Cycles path guiding) | off | Learns correctly (10× more guided samples toward the light), but **0.45–0.49× efficiency** in the doorway test scene: lookups cost more than the noise removed. Opt-in, as in Cycles |

### Bare-metal and algorithmic wins

| Bottleneck | Fix | Before → After (same session) |
|---|---|---|
| **Rasterizer setup**: every object's vertices were transformed *and lit* (Gouraud) before culling, and every triangle did 3 perspective divides | Small-triangle cull (a bounding box with no pixel centre is dropped before it's stored); vertices transformed where their triangles are assembled, divided once per vertex, and **lit only when a surviving triangle needs them**; an **AVX2 kernel rejects 8 triangles per step** (gathers + vector compares, no FMA so it rejects exactly what the scalar code would) | 21M tris (16k objects, 5% visible): **174 → 34 ms** (60 → 26 ms in the quiet full run). 1 thread: 1,953 → 408 ms. 60 FPS limit at 720p: **~2.6M → ~5.2M triangles** |
| **Display encode** (every viewport pixel, path tracer resolve, sky background): `pow()` per channel for sRGB | An exact table indexed by the float's exponent + 7 mantissa bits, storing each bucket's value and the one threshold where rounding steps up (correctly rounded for every float in [0, 1]), and **SSE4.1 (4 px) / AVX2 + FMA (8 px) tone-curve kernels** picked at run time from `cpu::features()` | 1080p Filmic, 1 thread: **97.8 → 6.3 ms (15.7×)**; all threads: 6.5 → 0.65 ms |
| **Deferred shading**: barycentrics, world position and normal matrix work recomputed for every pixel | Per-triangle setup once (screen-linear planes relative to vertex 0 for precision), reused while neighbouring pixels share the triangle; `pow()` removed from GGX Fresnel and the sky gradient | 4K shading pass: ~10% faster (34 → ~30 ms) |
| **À-Trous weights**: `pow(n·n', 64)` per tap | six squarings | (inside the denoiser timings above) |

### Honest negatives (pass 3)

- **Packing objects into fewer setup chunks did nothing on its own.** One chunk per object looked expensive (16k tile tables of ~4 KB, walked by every tile). Fixing it moved no time, because the real cost was the per-vertex lighting found by timing each stage. The packing stays, since the later fixes build on it.
- **Deferred shading only got ~10% faster.** After the per-triangle setup, the cost is spread evenly over material evaluation, lights and environment (~250 cycles each per pixel). Going further needs an 8-pixels-at-a-time (ISPC-style) shader, which wasn't done.
- **Single-precision `powf` isn't monotonic** at 8-bit rounding boundaries, so a table built from it inherits its glitches. The table is built from the double-precision curve instead. Plain `powf` itself misrounds about 1 float in 2.5 million.
- **Rays per second were overstated in pass 2.** The old counter estimated rays per path instead of counting them; it's now exact. The real built-in BVH rate is **22–47 Mrays/s**, not 69–231. The pass 2 table below keeps the original figures, marked as such.
- **The machine's load matters as much as many optimisations.** Unrelated runs differed by ~20%, so every before/after above is an A/B of two binaries in the same session.

## Pass 2: rendering, UVs, texturing and modeling tools

The second pass added five suites (`shading`, `pathtracer`, `uv`, `textures`, `modeling`) and three fixes came out of them.

### Limits found

| Subsystem | Result (on this machine) |
|---|---|
| Deferred PBR (visibility buffer + one shading pass) | 256 spheres: **6.0 ms at 720p, 11.8 ms at 1080p, 39.8 ms at 4K**. Shading costs ~4 ns/pixel; Gouraud is 1.5–4× cheaper |
| Sun shadow map, 2048² | ~7.7 ms to render; the 3×3 PCF lookup adds 0.4–2.7 ms per frame. (This said "cached until lights or casters move"; it was not cached until pass 6, task 0011.) |
| Path tracer throughput | *As first reported:* 231 Mrays/s (20k tris) → 69 Mrays/s (21M tris). **Corrected in pass 3 (exact ray counting): 47 → 22 Mrays/s** with the built-in BVH, 95 → 64 with Embree. Ray cost still grows ~logarithmically with scene size |
| Texture sampling (1 thread) | closest 22–73, bilinear 10–29, trilinear 10–15 Msamples/s; drops at 4K when the texture leaves the cache |
| LSCM unwrap | a single 65k-face island in **1.3 s**; typical seam-cut islands (a few thousand faces) in milliseconds |
| Edit-mode tools on 1M faces | edge loop 18 ms, loop cut 122 ms, mirror 61 ms, solidify 155 ms, recalculate normals 449 ms |

### Efficiencies found and applied

| Bottleneck | Fix | Before → After |
|---|---|---|
| **Path tracer BVH**: one flat BVH over every world-space triangle, rebuilt whenever anything moved | Two-level BVH like Cycles instancing: one object-space BVH per unique mesh, cached across rebuilds by a content hash and built in parallel, plus a small top-level BVH over instances (`PathTracer::build`) | 21M instanced tris: **34.3 s → 15 ms**. 1,024 unique meshes (1.3M tris): first build **1,853 → 106 ms**, moving one object **→ 9.9 ms**. Ray throughput also rose by ~28% at 21M tris (reported then as 54 → 69 Mrays/s, an overcount; see pass 3) because the working set shrank |
| **LSCM unwrap**: every CG step multiplied by A and then Aᵀ, single-threaded, and stopped relative to the initial residual (a good initial guess made it work *harder*) | Assemble the normal equations once as 2×2 block-sparse rows, block-Jacobi preconditioner, rows split across threads for large islands, tolerance relative to ‖Aᵀb‖ (`uvops::lscm_island`) | 65k-face island: **11.8 s → 1.1–1.3 s (≈10×)**; 16k faces: 1.83 s → 0.22–0.26 s |
| **Edit-mode topology queries**: every tool built an `unordered_map<edge, vector<face>>` over the whole mesh | Vertex→face table built with a counting sort (CSR); an edge's faces are the intersection of two short lists (`EdgeFaces` in `mesh.cpp`) | 1M faces: edge loop **897 → 18 ms (50×)**, loop cut 951 → 122 ms (8×), solidify 1,028 → 155 ms (6.6×), recalculate normals 3,112 → 449 ms (6.9×) |

### Robustness

The input fuzzer **found a real crash** after the UV Editor and Render tabs were added: middle-clicking a tab closed it *during* the recursive dock drawing, which freed dock nodes still on the call stack (a use-after-free that had been latent since the first version). Tab closes are now queued and applied after drawing. To make the next one faster to find, `blendity_stress` now prints a symbolised stack trace on a crash (DbgHelp, Windows), `BLENDITY_FUZZ_TRACE=1` logs every frame's events, `BLENDITY_FUZZ_SEED=n` changes the sequence, and the fuzzer presses the new shortcuts too. Five seeds × 6,000 frames pass in a debug build with checked iterators.

### Honest negatives (pass 2)

- **Very large single UV islands are still CG-bound.** Iterations grow with the island's diameter, so a 65k-face island takes ~1.2 s where Blender's direct solver is faster. Multigrid or a sparse Cholesky would fix it; in practice, seams keep islands small.
- **Mip-map generation is single-threaded**: 330 ms for a 4K texture on load. It runs once per image, so it was left alone.
- **The first shadow-map render in a run is slower** (12 ms at 640×360 vs ~7.7 ms after): first-touch allocation of the 16 MB depth buffer.

## Pass 1: editor, scene graph and meshes

### Limits found

| Subsystem | Limit (on this machine) |
|---|---|
| Software rasterizer, 1280×720 @ 60 FPS | **~2.6M triangles/frame** with all cores (82k single-threaded). Peak throughput ≈ 205M tris/s at 21M tris |
| Fill rate | 935 Mpix/s at 3840×2160 (8.9 ms for 256 spheres in 4K) |
| Catmull-Clark subdivision | Level 10 of a cube = **6.3M faces in 0.34 s**, 192 MB. Level 11 (25M faces, ~770 MB) is stopped by the test's 25M-face safety cap |
| Scene graph | 100,000 objects: moving a root and re-reading every world matrix takes 1.8 ms (flat) / 6.9 ms (tree) |
| Hierarchy window | 100,000 rows expanded: **7.7 ms** per editor frame (virtualised drawing) |
| Merge by Distance | 2.46M vertices in 0.59 s |
| Undo | One step on a scene holding 49M vertices: **0.27 ms** (copy-on-write) |
| Robustness | 6,000 frames of random clicks/drags/keys (10,621 events): no crash |

### Efficiencies found and applied

Each row was a measurable bottleneck in the first stress run. The old implementation is kept inside the stress test so the comparison can be reproduced.

| Bottleneck | Fix | Before → After |
|---|---|---|
| **Edge table** (wireframes, smoothing, subdivision): global sort and an `unordered_map` both cost ~50 ns per edge | Counting-sort corners into buckets by their lower vertex index (CSR), then dedupe each small bucket with insertion sort. Linear time, cache friendly (`Mesh::edges`) | 1.57M faces: **437 ms → 51 ms (8.5×)**; hash map was 985 ms |
| **Scene save**: `ostringstream` + `printf("%.9g")` for every float | String builder + `std::to_chars` (shortest exact round-trip; `snprintf` fallback) | 1.2 MB mesh: **55 ms → 4.2 ms (13×)**; 1M floats: 248 ms → 30 ms |
| **Scene load**: `istringstream` + `getline` copies every line; `strtof` | Zero-copy line reader over the buffer + `std::from_chars` | Mesh data: **86 → 313 MB/s (3.6×)**; object-heavy files 43 → 59 MB/s |
| **Catmull-Clark**: global `std::sort` of 64-bit corner keys, serial assembly with `push_back` | Bucketed edges that also yield the corners per edge (no scatter), parallel face points, edge points, vertex points and output into presized arrays | Level 9 (1.6M faces): **133 → 62 ms (2.2×)**; level 10: 606 → 344 ms |
| Save/load round-trip drift | The loader no longer re-normalises unit quaternions (changed the last float bits) | save → load → save is now byte-identical (unit test) |

### Design choices the numbers confirm

| Technique | Where | Measured effect |
|---|---|---|
| Dirty-flag world matrices | `GameObject::world_matrix` | Deep chain of 10,000: **0.52 ms vs 1,438 ms (2,783×)**. Turns O(n²) into O(n) |
| Object-ID buffer picking | `Renderer3D` / `RenderTarget::ids` | 0.004 µs per pick vs 415 µs (AABB ray cast, 10k objects) vs 1.4 ms (brute force, 1k objects) |
| AABB rejection before triangle tests | picking | 28–33× over brute force |
| Spatial hash merge | `meshops::merge_by_distance` | 153k verts: **19 ms vs 1.79 s (93×)** |
| Copy-on-write meshes (Blender's implicit sharing) | `Scene::clone`, `mesh_make_mutable` | 500 heavy objects: **0.27 ms vs 417 ms and 1.46 GB** for deep copies |
| Tile-parallel raster | `Renderer3D::flush` | 12.2× over single-threaded at 21M tris |
| Back-face culling | raster setup | 1.65–1.7× fewer pixels/tris processed (no-cull is 70% slower) |
| 64 px tiles | `RasterOptions::tile_size` | Best of 16/32/64/128/256 (7.15 ms vs 9.6 ms at 16 px and 10.4 ms at 256 px) |

### Honest negatives (what didn't help much)

- **Exact row spans in the rasterizer** (`span_rows`) gain only **~1–5%** on icospheres, because their triangles are small and compact. The trick pays off on long, thin triangles, so it stays on, but it's not a big win here.
- **Streaming kernels don't scale with cores.** Transforming 8M vertices (≈190 MB of traffic) stops at **~2.2× from 3 threads onward**: it's memory-bandwidth bound. The 2M-vertex version that fits in cache reached 9.2× in the quick run. Lesson (GEA Vol. I 3.5): keep hot data small and touch it once.
- **Flat hierarchies** gain little from dirty flags (1.6–1.8×). The benefit grows with depth.
- Object-heavy scene loading is now limited by per-object work (component creation, a `std::map` per component), not parsing: ~3.7 µs per object.

## The kernel's id bound (task 0157)
shaderc's optimiser inlines every function of the megakernel exhaustively, so each call of `trace` from `main`
costs a whole copy of the integrator. With two call sites (the camera's samples, a bake's) the software-BVH
variant reached 4,191,309 ids of SPIR-V's 4,194,303 and two more lines overflowed it - the compile failed and the
path tracer fell back to the CPU in silence. One call site: 2,216,807 ids (ray queries 2,197,372), the optimiser
19 s instead of 57-83 s, the same pictures. The "every device" test checks the GPU did the work now.

## GPU first use (task 0037)
The first GPU render of a session builds the kernel's pipeline (2.4 MB of SPIR-V). On the user's machine a cold
driver cache took about 80 s, on the editor's thread. Now it opens in the background: with the open slowed to 3 s
by a test hook, the slowest editor frame was 17-30 ms and the preview moved to the GPU after 3.3 s. With the
driver's cache warm, the pipeline takes 84-141 ms without Blendity's pipeline cache file and 9-13 ms with it.

## Deforming modifiers in place (task 0041)
A deforming modifier's field change on a 50k-face mesh used to copy the mesh, run the stack, rebuild the render
mesh and run MikkTSpace: 56 ms. Now the topology-changing head of the stack is cached, the deformers re-run on a
kept mesh, and the render mesh moves its vertices in place (normals by the build's function, tangents from UV
gradients): 6.6 ms, 8.3 ms with sharp edges (smoothing fans) (stress `modifiers_ngon`).

## Next candidates

- **During an Edit Mode drag:** draw the Game view less often than the Scene view (it is a third of the drag), and
  the 50k-face flat raster of the Scene view itself.
- **The 8-wide shader's rest:** the shadow lookup (gathers) and each pixel's end (reflections, ambient) 8 at a time.
- **The sky behind the views:** reuse it while the camera stays (0.5 ms a view), if slightly different background
  pixels are acceptable.
- **Incremental overlap checks** after an Edit Mode drag (a 50k-face mesh changed every frame outside a drag
  costs 332 ms, the check included).

Done since the last list: SIMD in the rasterizer (pass 3, in triangle setup rather than the per-pixel edge functions, which the timings showed aren't the bottleneck), a direct sparse solver for large LSCM islands (Eigen), and a real broad phase for physics (Jolt).

1. SIMD vertex transform in the rasterizer's fused vertex stage (8 vertices per step).
2. 4-wide BVH traversal in the built-in path tracer, for builds without Embree (GEA Vol. I 4.10).
3. Reuse the path tracer's per-mesh BVH for Edit Mode face picking (currently linear in triangle count).
4. Parallel mip-map generation for 4K+ textures.
5. Replacing the per-component `std::map` in the scene loader with a flat vector.
6. A uniform-grid broad phase for the fallback `physics_step` (O(bodies²) without Jolt).

## Dynamic Subdivision (task 0239)

A dab on a cage with a Subdivision Surface, measured in `tests_round259` (the headless test, the same run for both
columns): the chain recomputes the points the moved cage vertices reach; the whole subdivision is what the modifier
did per change before (and what any other head stack still does).

| Cage, brush | Out | Recomputed by the chain | The chain's update | The whole subdivision |
|---|---|---|---|---|
| 1,490-vertex sphere, a 6-px dab, level 1 | 5,954 | 123 | 0.01 ms | 0.38 ms |
| the same, level 2 | 23,810 | 645 | 0.04 ms | 1.76 ms |
| the same, level 3 | 95,234 | 2,913 | 0.13 ms | 5.97 ms |

## DynaMesh (task 0240)

`meshops::dynamesh` in `tests_round260` (headless, one run; the columns, the surface nets and one relaxation pass):

| Input | Resolution | Out | Time |
|---|---|---|---|
| a 6,050-vertex UV sphere | 64 | 19,320 quads | 29 ms |
| the same | 128 | 77,272 quads | 148 ms |
| two such spheres overlapping by half a radius (12,100 vertices) | 64 | 10,992 quads, one shell | 16 ms |
| the same | 128 | 44,126 quads, one shell | 69 ms |

## Quad Remesh (task 0241)

`meshops::quad_remesh` (QuadriFlow) in `tests_round261`, headless, one run; in the editor it runs on a worker, and the
slowest editor frame while it worked is the second number.

| Input | Target | Out | Time | Slowest editor frame meanwhile |
|---|---|---|---|---|
| the 6k-vertex sphere (5,952 faces) | 2,000 | 2,113 quads | about 2.5 s | 29 ms |
| two merged spheres (DynaMesh at 48 first) | 3,000 | 2,917 quads, one shell | about 6 s | 32 ms |
| a cube | 200 | 197 quads | 130 ms | - |
| a 48 x 32 UV sphere | 600 | 672 quads | 467 ms | - |

## Dyntopo (task 0242)

A ten-dab console stroke on the 6k-vertex sphere in `tests_round262` (headless, one run), the brush 10 px, the detail a
quarter of its radius: a dab that changed faces bumps the mesh's version, so its vertex-face table and render mesh are
rebuilt whole (the stroke's tombstones still in the arrays). The cost grows with the mesh: the open item ADR 0078 names.

| Stroke | Time |
|---|---|
| ten dabs, Dyntopo off (a delta stroke) | 1.0 ms |
| ten dabs, Dyntopo on (tessellate, then move; the tables rebuilt on each dab that changed faces) | 22.5 ms |

## Mesh maps (task 0243)

`tests_round263` (headless, three runs): the five maps of a 48 x 32 UV sphere (1,538 vertices) at 256 x 256 in its own
UVs with 16 samples - 63,744 covered texels, two rays a sample (occlusion out, thickness in), the path tracer's BVH
built on the mesh alone. A 1,024 bake is sixteen times the texels. The bake and the PNG writes run on a worker under
`run_background`; the editor's frames went on meanwhile.

| Bake | Rays | Time |
|---|---|---|
| the sphere at 256, 16 samples | 2,039,808 | 27-37 ms |
| the editor's slowest frame while a 256 bake ran (after the cold frames) | | 4-14 ms |

## The layer stack on a surface (task 0244)

`tests_round264` (headless, one run): a surface of a masked Fill, Noise, Blur (radius 4), Edge Wear, an anchored
Levels. The rect engine keeps the composite below the edited layer and redoes the layers from it up inside the edited
rectangle grown by the filters' halo; for surfaces the box filter sums each window directly (O(r) a texel; running sums
carry every earlier texel's rounding into the result, so the rect could not be bitwise the full evaluation) - tiling
textures keep their running sums. Full evaluations run on a worker, which also builds the images and their mips.

| Evaluation | Time |
|---|---|
| the whole stack at 2048 (direct window sums) | 300-400 ms over the runs |
| the composite below the Noise (layer 1) at 2048 | 110-180 ms |
| a 128 x 128 rect from the Noise up at 2048 (halo 10) | 90-120 ms |
| the editor's slowest frame while a 1024 surface's worker ran | 15-45 ms |

## Painting on the model (task 0245)

A dab walks every render-mesh triangle (720 on the test's sphere), skips those whose screen bounds miss the disc, and
rasterizes the rest in UV space with a projection and a depth-plane read per texel; a stroke's undo step holds the
64 x 64 tiles it touched (12 bytes a texel, before and after). The view follows the dab through the albedo texture's
rows on the card; the stack re-evaluates on the surface's worker when the stroke ends.

| Stroke on a 1k surface (`tests_round265`) | Texels | Undo step |
|---|---|---|
| a 40 px dab on a sphere filling a third of the view | 7,119 | the tiles touched, not the 4 MB image |
| a fill of the whole object (720 triangles) | 995,680 | every tile |

## Smart materials and texture sets (task 0246)

Applying a smart material is a stack edit: the group's layers are redone above the edited position by the rect engine,
on the surface's worker. An export evaluates the whole surface once and writes one PNG a map (uncompressed, on the main
thread - the `export` command's cost, not a frame's). A 2D dab writes the disc's texels directly, no triangle walk.

| `tests_round266` | Measured |
|---|---|
| Worn Steel on a 256 surface of a subdivided cube with its maps | metallic mean 1.000 over 35,728 texels; the edge band's luminance 0.706 against the face centres' 0.565 |
| a 16-texel 2D dab | 1,000 texels about its UV, none elsewhere |

## The hand-painted look (task 0247)

A Bristle dab costs `bristles` (12) small stamp evaluations a texel on top of 0245's projection; Flat and Round one. Wet
mixing adds a colour unpack per texel the brush goes over; Smudge one neighbour read, Blend nine. `paint bakelight` is a
dot product a texel of the mesh maps on the main thread (a 1k map: a few milliseconds; the rays were the bake's cost).
The filters run per texel inside the rect engine's rectangle, single-threaded like Levels.

| `tests_round267` | Measured |
|---|---|
| a wet 0.5 blue stroke over red (a 6x cube, size 30, 8 dabs) | 2,933 mixed texels, 339 pure blue |
| the baked light from +X on a 4x sphere's 128 maps | 0.985 on +X against 0.652 on -X |

## Stylized environments (task 0248)

A Stroke object's mesh is rebuilt from its list on every stroke (positions appended: thousands of cards in one pass; a
forest would want chunks). A scatter dab casts one ray a candidate point plus a triangle walk of the hit mesh a point
when a mask is set. Fog is a mix per lit pixel in every renderer; the sky's disc and band two dot products a background
pixel.

| `tests_round268` | Measured |
|---|---|
| `canopyfill 1 100` | 100 cards, 424 vertices, one rebuild |
| a scatter dab of density 4 in a 1 m disc | 13 instances, one step |

## Pass 22: posing, scrubbing and playback, measured (round 468, task 0444)

A measurement round: nothing is faster yet. It adds the counters (`pose_counts()`, the Profiler's Posing block), the
scripted drags (`perf drag`, `perf clip`, `perf pick`), a stand-in avatar and world (`benchscene avatarlike` /
`avatarworld`), the stress section `posing` and `tools/bench_world.py --posing`, and takes the baseline the fix rounds
(469 to 474) are judged against. The goal is 16.7 ms a frame (60 a second) in a window on the card.

**How it was measured.** One machine (the owner's), the build with Blender's libraries, 2026-11-10. Other sessions build
on this machine, so every timed piece ran under a watcher that samples every 5 s for compilers, linkers, test and stress
runs, other editors, Unity, and the Linux VM's load, by executable path; a piece starts only after 120 s with none and is
ended when one appears - except, in the two pieces that open the owner's Unity scene, the Unity editor that import
itself starts and a Linux VM sample under one core (the editor's own probe), which were let pass and are listed. Each
piece below says what the watcher saw. The owner's own editor stayed open throughout (parked;
its CPU seconds were logged each minute).

| piece | window | what the watcher saw |
|---|---|---|
| the stress baseline (`posing`, `animation`), saved into `stress/results/baseline.md` | 11:37:14 - 11:40:38 | nothing |
| the check against it, run twice | 11:43:02 - 11:46:26, 14:11:17 - 14:14:36 | nothing |
| the owner's avatar alone | 11:57:25 - 12:17:38 | nothing |
| the owner's world alone | 12:22:33 - 12:23:30 | the Unity editor the bench's own scene import starts |
| the avatar in the world | 13:29:25 - 14:08:49 | the bench's own Unity (4 samples, 13:29:33 - 13:31:31: as the two headless runs opened the scene), the Linux VM at 26 % of a core (1 sample, 13:32:23: during the windowed orbit row). No sample during the windowed posing rows (13:32:40 on) |
| cold (a never-run exe name, an empty cache folder) | 14:16:39 - 14:21:00 | nothing |
| main's build against the round's | 14:23:03 - 14:25:00 | nothing |

**Not measured, or not settled:**
- The settings rows (Record, Preview, a second view, trails, ...) on the owner's avatar in the owner's world: the piece
  took over two minutes a row in a window and its first run was cut at 54 minutes; the rerun left them out. The stand-in's
  settings table below is the only one.
- **The check does not pass yet.** Two rows of the stand-in have two states: "the clip playing" with the Inspector on a
  skinned mesh, and with the Rigging window open, read 22 ms in the baseline run and the cold run and 32 ms in the two
  check runs (one of them in the second) - the Scene view was drawn on 12 of 30 frames in one state and on 20 of 30 in
  the other. All four runs were quiet, so it is the editor, not the machine: how often a playing clip redraws the view is
  not fixed. Cause not found; it goes to round 472 (record / scrub / play). The rows stay as they are, so
  `perf_suite.py --check` can fail on them until then.
- On the owner's avatar alone, in a window, "IK: the left hand's target moved" (with and without Record) moved nothing
  (0 meshes deformed, 4 ms): the same row moved the arm headless (43.3 ms, in the local report) and in the world (62 ms). Not a fast row - a row
  that did not run. "FK: an upper arm" and "Puppet: the left hand" are refused on this avatar everywhere (below).
- Whether opening a real window starts the Linux VM through the editor's MoonRay probe (`wsl.exe`): seen twice as a VM
  load spike right after a window opened, not proven. The VM was kept up and idle for the later pieces.

### What a posed frame costs (the answer)

On the stand-in (292 bones, 15 skinned meshes, 139,912 triangles) no posing row meets 16.7 ms: a gizmo, G / R or Puppet
drag costs 48 to 63 ms a frame alone on the card and 65 to 80 ms in the stand-in world; a scrub 55 to 123 ms; Play with
the springs 87 to 108 ms. The owner's avatar agrees: 34 to 68 ms alone, 58 to 91 ms in the world, a scrub or a playing
clip 76 to 192 ms. Orbiting and standing still are fine on the card (2 to 16 ms on the stand-in, 4 to 10 ms on the
owner's avatar and world); on the CPU an orbit of either world is 33 ms.

Ranked, from the owner's avatar in a window (ms a frame; the third table below has every row):

1. **Render meshes rebuilt whole, and their tangents with them: up to 36 ms with one view, 74 ms with two.** Every posed
   frame up to 9 of the avatar's 13 moved meshes refuse the in-place move and are built again (`tangents built whole` 2 to
   22 ms, `render meshes built whole` 3 to 14 ms). The reason, counted exactly: the meshes are smooth-by-angle (60
   degrees), and at 1 to 135 corners on sliver faces the split decision flips with the pose, so the corner layout
   "changed". Round 470.
2. **Every mesh goes to the card whole, every frame: 6 to 17 ms, 4.8 to 5.9 MB a frame** (twice that with a Game view).
   A moved mesh needs positions and normals only. Round 470.
3. **Skinning: 8.7 ms, of all 13 meshes, whatever moved.** A rigid move of the avatar's root deforms all 13 (nothing
   deforms: the root is above every bone); one leg bone deforms all 13. Twice with a second view or in Play (26 deforms
   a frame). Round 469.
4. **Normals: 2 to 11 ms**, recomputed for whole meshes. Rounds 469 / 470.
5. **Skin keys: 4.6 to 9.3 ms, 78 to 156 hashes a frame** for 13 meshes (six a mesh, seven in the world; up to twelve
   with a second view), and 52
   hashes (2.7 ms) while a *prop* of the world moves and the avatar stands still. Round 469.
6. **Record: 11 ms** on the frame's drag when on. Round 472.
7. **The world: +23 to +35 ms on a posed frame** against the avatar alone (the same parts grow a little each: more
   refused moves, `scene hashes` 2 to 5.5 ms, `instances gathered`), though the world alone holds 8 ms. Round 471.
8. **Cheap, and left alone:** constraints (0.1 to 0.4 ms, VRChat's included), the IK solver itself (0.01 ms for four
   chains), shape keys, outlines (none on the owner's avatar), the window panels.

Also found:
- **The pose is drawn a frame late.** Solving the constraints once more after each drawn frame of an IK-target drag
  moved the hand by up to 16.5 mm (30 of 35 frames; 0 after the last): the frame drew the limb where the solver had it
  before the target moved. Round 472.
- **The owner's avatar has no arms in its humanoid map** ("the rig Armature has no Left Upper Arm", no left-hand Puppet
  control), so its arm rows are refused; suspected: its `_sup` twist bones stop the walk down the arm (`next_down` in
  `gait.cpp`, `limb_of` in `ik.cpp`). Round 473.
- **First use** stays near its 100 ms budget, not far over: the first Puppet drag's longest frame 104 ms (the body
  model, the rig analysis, the pose prior), the first Preview on 110 ms (106 cold), the first Record on 100 ms (101
  cold). A cold pipeline cache changes nothing that matters here.
- **The counters cost nothing that shows:** main's build against this round's on `editor_render` and `world_like`, 0
  findings; on `responsiveness` two longest-frame rows moved (3.2 to 4.5 ms, 0.9 to 2.3 ms, both far inside their
  budgets, single frames).
- **AutoPhysics** stalls one frame for 86 ms (over its 50 ms budget); the 201-track clip evaluates in 0.75 ms against a
  0.5 ms target (as before this round).

### The stand-in (`blendity_stress --only posing`; in `stress/results/baseline.md`)

Headless frames, stricter than a window; `(n)` is the longest frame; **OVER** is against 16.7 ms.

| ms a frame (the longest) | alone, CPU | alone, card | world alone, CPU | world alone, card | in the world, CPU | in the world, card |
|---|---|---|---|---|---|---|
| idle | 2.56 (2.7) | 2.54 (2.6) | 1.39 (1.5) | 1.92 (2.2) | 3.23 (3.7) | 5.24 (24.7) |
| orbiting the Scene view | 11.08 (11.5) | 7.03 (7.2) | 33.85 (35.9) | 9.14 (9.9) | 33.21 (37.3) | 15.53 (17.1) |
| the Rotate gizmo on the chest (FK) | 39.20 (40.4) | **49.90 (52.5) OVER** |  |  | 76.60 (79.6) | **65.25 (70.2) OVER** |
| the Move gizmo on the left hand's IK target | 33.54 (43.2) | **48.39 (54.6) OVER** |  |  | 70.73 (80.0) | **66.53 (75.6) OVER** |
| the Move gizmo on the left elbow's pole (the arm bent first) | 33.71 (41.8) | **52.91 (60.4) OVER** |  |  | 70.97 (79.6) | **68.84 (73.1) OVER** |
| a Puppet handle (the left hand, AutoPosing on) | 46.35 (106.8) | **63.10 (67.5) OVER** |  |  | 85.47 (140.4) | **78.41 (82.9) OVER** |
| G on the left hand's IK target | 33.32 (41.8) | **55.82 (70.0) OVER** |  |  | 71.17 (79.7) | **75.53 (87.8) OVER** |
| R on the chest (the Blender keymap) | 38.91 (39.5) | **59.38 (63.3) OVER** |  |  | 76.16 (78.7) | **79.68 (82.8) OVER** |
| a scrub on the Animation window's ruler, Scene + Game view | 62.69 (80.9) | **93.60 (120.3) OVER** |  |  | 97.71 (125.1) | **123.04 (150.3) OVER** |
| the clip playing, Scene + Game view | 37.52 (83.1) | **42.09 (123.2) OVER** |  |  | 42.18 (126.7) | **82.38 (165.9) OVER** |
| a scrub on the Animation window's ruler, Scene view only | 35.40 (45.5) | **55.13 (74.9) OVER** |  |  | 75.13 (95.8) | **67.89 (103.8) OVER** |
| the clip playing, Scene view only | 24.29 (46.4) | **18.95 (68.1) OVER** |  |  | 38.41 (96.6) | **31.78 (85.6) OVER** |
| Play with the springs | 65.89 (69.5) | **86.69 (101.1) OVER** |  |  | 125.15 (130.8) | **107.87 (115.6) OVER** |
| a prop moved with the Move gizmo |  |  | 16.11 (16.9) | 8.37 (8.7) | 22.53 (23.1) | 15.46 (18.2) |

| press / first move / release ms | alone, CPU | alone, card | world alone, CPU | world alone, card | in the world, CPU | in the world, card |
|---|---|---|---|---|---|---|
| the Rotate gizmo on the chest (FK) | 9.5 / 46.0 / 35.2 | 4.9 / 45.6 / 53.3 |  |  | 44.1 / 84.9 / 78.5 | 12.4 / 55.8 / 65.2 |
| the Move gizmo on the left hand's IK target | 8.5 / 2.7 / 33.1 | 4.9 / 2.6 / 52.2 |  |  | 46.3 / 3.4 / 74.3 | 16.9 / 3.4 / 70.9 |
| the Move gizmo on the left elbow's pole (the arm bent first) | 8.5 / 2.7 / 34.7 | 6.7 / 2.7 / 55.2 |  |  | 45.2 / 3.4 / 77.2 | 23.2 / 3.3 / 70.0 |
| a Puppet handle (the left hand, AutoPosing on) | 9.7 / 2.9 / 44.6 | 8.6 / 2.7 / 64.1 |  |  | 43.1 / 3.9 / 89.8 | 24.4 / 3.3 / 81.1 |
| G on the left hand's IK target | 2.6 / 8.8 / 32.8 | 2.5 / 8.6 / 57.4 |  |  | 3.3 / 46.7 / 73.8 | 3.4 / 23.8 / 75.7 |
| R on the chest (the Blender keymap) | 2.6 / 45.5 / 36.7 | 2.6 / 65.0 / 58.5 |  |  | 3.3 / 83.8 / 75.8 | 3.2 / 89.0 / 79.2 |
| a scrub on the Animation window's ruler, Scene + Game view | 4.2 / 4.3 / 3.5 | 21.6 / 21.1 / 3.5 |  |  | 6.0 / 5.9 / 4.1 | 51.2 / 52.6 / 4.2 |
| a scrub on the Animation window's ruler, Scene view only | 3.8 / 3.9 / 3.0 | 3.9 / 4.3 / 3.3 |  |  | 5.5 / 5.5 / 3.7 | 5.3 / 5.9 / 3.8 |
| a prop moved with the Move gizmo |  |  | 18.3 / 20.4 / 26.2 | 8.9 / 8.3 / 8.9 | 22.9 / 26.5 / 31.8 | 13.4 / 19.1 / 14.1 |

| in the world, with | on | card |
|---|---|---|
| Record on | the IK-target drag | **80.13 (89.8) OVER** |
| Preview off | the IK-target drag | **69.42 (72.2) OVER** |
| the Game view beside the Scene view | the IK-target drag | **67.58 (78.2) OVER** |
| the Game view beside the Scene view | the clip playing | **89.82 (161.1) OVER** |
| the Game view beside the Scene view and Other Views Follow Drags on | the IK-target drag | **139.57 (151.6) OVER** |
| trails, onion skins and the zoetrope (Record on) | the IK-target drag | **86.28 (120.5) OVER** |
| trails, onion skins and the zoetrope (Record on) | a scrub | **131.70 (182.8) OVER** |
| Centre of Mass shown | the IK-target drag | **74.16 (85.9) OVER** |
| Centre of Mass shown | the clip playing | **24.45 (87.6) OVER** |
| the Avatar window open | the IK-target drag | **77.77 (95.8) OVER** |
| the Avatar window open | the clip playing | **32.11 (85.0) OVER** |
| the Inspector on the Armature | the clip playing | **22.21 (89.7) OVER** |
| the Inspector on a skinned mesh | the clip playing | **21.98 (85.5) OVER** |
| the Rigging window open (its Walk section) | the IK-target drag | **75.39 (100.8) OVER** |
| the Rigging window open (its Walk section) | the clip playing | **22.30 (87.5) OVER** |
| Realtime GI on, Lighting Updates Automatic | the IK-target drag | **104.09 (123.6) OVER** |
| Realtime GI on, Lighting Updates Manual | the IK-target drag | **68.76 (75.8) OVER** |
| Live Link with a client | the IK-target drag | **78.28 (84.6) OVER** |
| Live Link with a client | the clip playing | **49.87 (99.4) OVER** |
| surface snapping (Ctrl+Shift held) | the IK-target drag | **73.32 (76.3) OVER** |
| an F12 Live Preview | the IK-target drag | **78.54 (115.3) OVER** |
| a path-traced view open (Camera Preview rendered, locked to the Main Camera) | the IK-target drag | **850.60 (878.0) OVER** |

| first use | ms | budget ms | budget |
|---|---|---|---|
| the first posed frame after the avatar is built (one bone turned, one frame) | 56.4 | 100.0 | ok |
| the second posed frame (one bone turned, one frame) | 43.7 | 100.0 | ok |
| the first Puppet drag, its press frame | 4.7 | 100.0 | ok |
| the first Puppet drag, its first move frame | 2.5 | 100.0 | ok |
| the first Puppet drag, its longest frame (the body model, the rig analysis, the pose prior) | 103.7 | 100.0 | OVER |
| the second Puppet drag, its press frame | 5.3 | 100.0 | ok |
| the second Puppet drag, its first move frame | 2.8 | 100.0 | ok |
| the second Puppet drag, its longest frame | 66.6 | 100.0 | ok |
| the first Preview on (the command and its frame) | 110.3 | 100.0 | OVER |
| the first Record on (the command and its frame) | 99.8 | 100.0 | ok |
| entering Play (the command and its frame) | 97.2 | 100.0 | ok |
| leaving Play (the command and its frame) | 10.7 | 100.0 | ok |

| operation | longest frame ms | mean frame ms | total s | frames | in the tray | budget |
|---|---|---|---|---|---|---|
| Walk Cycle (walk cycle) | 31.1 | 31.1 | 0.03 | 1 | - | ok |
| Retarget the clip onto a second rig (anim retarget Humanoid) | 40.4 | 40.4 | 0.04 | 1 | - | ok |
| AutoPhysics (body physics) | 86.0 | 86.0 | 0.09 | 1 | - | OVER |
| the ragdoll (body ragdoll show) | 42.3 | 3.7 | 0.40 | 108 | Ragdoll | ok |
| FK / IK switch (autopose fk larm) | 3.3 | 3.3 | 0.00 | 1 | - | ok |
| FK / IK switch back (autopose ik larm) | 3.3 | 3.3 | 0.00 | 1 | - | ok |
| Match IK to FK (autopose match larm) | 3.2 | 3.2 | 0.00 | 1 | - | ok |

| at rest | frames that asked for another | views drawn | constraint moves |
|---|---|---|---|
| the avatar at the origin, after a pose | 0 | 0 | 0 |
| the avatar 5,000 m from the origin, after a pose | 0 | 0 | 0 |

| alone (round 468: from vgroups) | ms | second ms |
|---|---|---|
| Skin pose change, 49922 vertices, 3 bones: Linear / Dual Quaternion | 6.25 | 6.27 |
| IK: a humanoid's 4 chains, targets moved / nothing moved | 0.0100 | 0.0040 |
| IK: the same rig among 20k objects, nothing moved | 0.1745 | - |

### The owner's avatar and world (measured locally; `tools/bench_world.py --posing`)

The avatar (13 skinned meshes that move) and the world are the owner's own projects: read from scratch copies, compared
by their file count, total size and newest change time before and after (unchanged), nothing of them is in the repository. A real window on the card, 120 frames
a row, `(n)` the longest. The upper-arm and left-hand rows read as an idle frame because the avatar refuses them; the
two IK left-hand rows of the avatar alone did not move it (see "Not measured" above).

| windowed, on the card: ms a frame (presented by the system) | the avatar alone | the world alone | the avatar in the world |
|---|---|---|---|
| still: the Scene view | 3.8 (8.6) | 8.3 (9.2) | 7.9 (11.4) |
| orbiting the Scene view | 3.9 (9.0) | 8.2 (9.4) | 9.6 (10.8) |
| the whole avatar moved (its root selected) | 50.7 (58.6) |  | 82.8 (91.9) |
| FK: the chest turned | 51.2 (59.6) |  | 81.1 (90.0) |
| FK: an upper leg turned | 33.8 (41.8) |  | 58.1 (68.0) |
| FK: an upper arm turned | 3.9 (8.7) |  | 9.0 (11.4) |
| Puppet: the hips' handle | 56.4 (65.1) |  | 90.6 (100.0) |
| Puppet: the head's handle | 67.8 (76.1) |  | 90.5 (100.0) |
| Puppet: the left hand's handle | 4.2 (8.3) |  | 8.7 (11.5) |
| scrubbing, Scene view only | 75.5 (84.8) |  | 103.9 (116.2) |
| the clip playing, Scene view only | 77.6 (91.3) |  | 105.5 (121.9) |
| scrubbing, Scene + Game view | 140.4 (148.5) |  | 173.7 (195.6) |
| the clip playing, Scene + Game view | 161.2 (167.7) |  | 191.8 (214.7) |
| Play with the springs | 73.8 (76.0) |  | 108.4 (112.2) |
| IK: the left hand's target moved | 4.0 (9.8) |  | 61.7 (71.4) |
| IK: the left foot's target moved | 43.2 (51.6) |  | 66.1 (75.9) |
| IK: the target moved, Record on | 4.0 (8.0) |  | 75.1 (84.7) |
| IK: the clip playing, Scene view only | 81.2 (95.5) |  | 110.2 (123.4) |
| a prop of the world moved |  | 12.3 (12.0) | 19.5 (28.0) |

| where the frame goes (windowed, on the card; ms a frame, the biggest first; nested parts left out) | the avatar alone | the world alone | the avatar in the world |
|---|---|---|---|
| still: the Scene view | rig overlay 1.1, skin keys 0.2, scene hashes 0.1, vrchat constraints 0.1, shape key hashes 0.1, window inspector 0.1, window hierarchy 0.0 | instances gathered 0.5, rig overlay 0.5, window hierarchy 0.0, scene hashes 0.0, window inspector 0.0 | rig overlay 1.4, instances gathered 0.6, skin keys 0.2, vrchat constraints 0.1, scene hashes 0.1, shape key hashes 0.1, window inspector 0.1 |
| orbiting the Scene view | rig overlay 1.1, skin keys 0.2, scene hashes 0.1, vrchat constraints 0.1, shape key hashes 0.1, window inspector 0.1, window hierarchy 0.0 | instances gathered 0.7, rig overlay 0.4, window hierarchy 0.0, scene hashes 0.0, window inspector 0.0 | rig overlay 1.4, instances gathered 0.6, skin keys 0.2, vrchat constraints 0.2, scene hashes 0.1, shape key hashes 0.1, window inspector 0.1 |
| the whole avatar moved (its root selected) | normals 10.6, skinning 9.0, mesh uploads 6.7, skin keys 5.1, render meshes moved in place, the rest 4.3, tangents built whole 2.4, scene hashes 2.4 |  | normals 9.4, tangents built whole 9.3, mesh uploads 9.0, skinning 8.8, skin keys 4.7, render meshes built whole 3.8, render meshes moved in place, the rest 3.5 |
| FK: the chest turned | normals 9.0, skinning 8.7, mesh uploads 7.7, tangents built whole 4.8, skin keys 4.8, render meshes moved in place, the rest 3.3, scene hashes 2.2 |  | tangents built whole 9.3, mesh uploads 9.0, normals 8.8, skinning 8.8, skin keys 4.7, render meshes built whole 3.8, render meshes moved in place, the rest 3.0 |
| FK: an upper leg turned | skinning 8.7, mesh uploads 6.1, skin keys 4.8, tangents 2.4, scene hashes 2.2, normals 1.9, render meshes moved in place, the rest 1.6 |  | skinning 8.7, mesh uploads 6.6, skin keys 4.7, scene hashes 2.3, tangents 2.3, normals 1.9, render meshes moved in place, the rest 1.5 |
| FK: an upper arm turned | rig overlay 1.1, skin keys 0.2, scene hashes 0.1, vrchat constraints 0.1, shape key hashes 0.1, window inspector 0.1, window hierarchy 0.0 |  | rig overlay 1.4, instances gathered 0.6, skin keys 0.2, vrchat constraints 0.2, scene hashes 0.1, shape key hashes 0.1, window inspector 0.1 |
| Puppet: the hips' handle | normals 10.0, skinning 8.7, mesh uploads 8.3, tangents built whole 5.3, skin keys 4.7, render meshes moved in place, the rest 4.0, puppet controls 2.6 |  | tangents built whole 12.8, mesh uploads 10.0, normals 9.6, skinning 8.7, render meshes built whole 5.3, skin keys 4.6, render meshes moved in place, the rest 3.3 |
| Puppet: the head's handle | tangents built whole 12.9, mesh uploads 10.4, normals 9.7, skinning 8.8, render meshes built whole 5.2, skin keys 4.7, render meshes moved in place, the rest 3.4 |  | tangents built whole 12.8, mesh uploads 10.0, normals 9.6, skinning 8.7, render meshes built whole 5.3, skin keys 4.6, render meshes moved in place, the rest 3.3 |
| Puppet: the left hand's handle | rig overlay 1.1, window inspector 0.2, skin keys 0.2, scene hashes 0.1, window hierarchy 0.1, vrchat constraints 0.1, shape key hashes 0.1 |  | rig overlay 1.4, instances gathered 0.6, window inspector 0.2, skin keys 0.2, vrchat constraints 0.1, scene hashes 0.1, window hierarchy 0.1 |
| scrubbing, Scene view only | tangents built whole 16.6, mesh uploads 13.7, render meshes built whole 10.3, normals 9.3, skinning 8.8, skin keys 4.8, render meshes moved in place, the rest 2.3 |  | tangents built whole 19.2, mesh uploads 15.1, render meshes built whole 11.9, normals 9.0, skinning 8.7, skin keys 5.4, scene hashes 3.3 |
| the clip playing, Scene view only | tangents built whole 19.5, mesh uploads 13.0, render meshes built whole 12.2, skinning 8.7, normals 8.6, skin keys 4.7, scene hashes 2.2 |  | tangents built whole 22.2, mesh uploads 14.0, render meshes built whole 13.7, skinning 8.7, normals 8.5, skin keys 5.3, scene hashes 3.4 |
| scrubbing, Scene + Game view | tangents built whole 32.3, mesh uploads 27.2, render meshes built whole 20.6, normals 18.2, skinning 17.4, skin keys 7.2, render meshes moved in place, the rest 4.6 |  | tangents built whole 38.1, mesh uploads 31.3, render meshes built whole 23.5, normals 17.9, skinning 17.5, skin keys 7.8, render meshes moved in place, the rest 3.9 |
| the clip playing, Scene + Game view | tangents built whole 41.7, mesh uploads 35.0, render meshes built whole 26.3, skinning 17.6, normals 17.0, skin keys 8.4, scene hashes 4.0 |  | tangents built whole 46.1, mesh uploads 37.4, render meshes built whole 28.3, skinning 17.6, normals 17.0, skin keys 9.3, scene hashes 5.5 |
| Play with the springs | skinning 17.2, mesh uploads 11.2, tangents built whole 9.7, render meshes built whole 8.3, normals 6.8, skin keys 4.8, springs 4.3 |  | skinning 17.5, mesh uploads 11.7, tangents built whole 10.6, render meshes built whole 9.2, normals 6.7, skin keys 5.5, springs 4.3 |
| IK: the left hand's target moved | rig overlay 1.2, skin keys 0.2, scene hashes 0.1, window hierarchy 0.1, vrchat constraints 0.1, window inspector 0.1, shape key hashes 0.1 |  | skinning 8.9, mesh uploads 7.2, skin keys 4.8, tangents built whole 3.0, scene hashes 2.4, tangents 2.0, normals 2.0 |
| IK: the left foot's target moved | mesh uploads 9.9, skinning 8.7, skin keys 4.8, render meshes built whole 3.9, tangents built whole 2.8, normals 2.4, scene hashes 2.1 |  | mesh uploads 9.2, skinning 8.9, skin keys 4.8, render meshes built whole 4.0, tangents built whole 2.9, normals 2.4, scene hashes 2.3 |
| IK: the target moved, Record on | rig overlay 1.2, skin keys 0.2, scene hashes 0.1, window hierarchy 0.1, vrchat constraints 0.1, window inspector 0.1, shape key hashes 0.1 |  | record 11.2, skinning 8.9, mesh uploads 7.7, skin keys 4.7, tangents built whole 4.0, render meshes built whole 2.5, normals 2.3 |
| IK: the clip playing, Scene view only | tangents built whole 21.2, mesh uploads 14.1, render meshes built whole 13.2, skinning 8.7, normals 8.6, skin keys 4.8, scene hashes 2.1 |  | tangents built whole 22.4, mesh uploads 17.5, render meshes built whole 13.8, skinning 9.0, normals 8.5, skin keys 5.4, scene hashes 3.4 |
| a prop of the world moved |  | instances gathered 0.7, rig overlay 0.6, scene hashes 0.1, window inspector 0.1, window hierarchy 0.1 | skin keys 2.7, rig overlay 1.4, scene hashes 1.1, shape key hashes 0.8, instances gathered 0.6, vrchat constraints 0.1, window inspector 0.1 |

| counts a frame (windowed, on the card): skin keys, skin deforms, moves in place refused, render meshes built whole, meshes sent whole, upload KB, scene hashes, instances built | the avatar alone | the world alone | the avatar in the world |
|---|---|---|---|
| still: the Scene view | 3.2 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.1 / 0.0 | 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.1 / 1.0 | 3.2 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.1 / 1.0 |
| orbiting the Scene view | 3.2 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.1 / 0.0 | 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.1 / 1.0 | 3.2 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.1 / 1.0 |
| the whole avatar moved (its root selected) | 78.0 / 13.0 / 0.6 / 0.6 / 13.0 / 5877.1 / 2.0 / 1.0 |  | 78.0 / 13.0 / 2.0 / 2.0 / 13.0 / 5877.9 / 2.0 / 1.0 |
| FK: the chest turned | 78.0 / 13.0 / 1.1 / 1.1 / 13.0 / 5467.3 / 2.0 / 1.0 |  | 78.0 / 13.0 / 2.0 / 2.0 / 13.0 / 5461.4 / 2.0 / 1.0 |
| FK: an upper leg turned | 78.0 / 13.0 / 0.0 / 0.0 / 13.0 / 5125.1 / 2.0 / 1.0 |  | 78.0 / 13.0 / 0.4 / 0.4 / 13.0 / 5182.1 / 2.0 / 1.0 |
| FK: an upper arm turned | 3.2 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.1 / 0.0 |  | 3.2 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.1 / 1.0 |
| Puppet: the hips' handle | 78.0 / 13.0 / 1.2 / 1.2 / 13.0 / 5880.6 / 2.0 / 1.0 |  | 78.0 / 13.0 / 3.0 / 3.0 / 13.0 / 5881.0 / 2.0 / 1.0 |
| Puppet: the head's handle | 78.0 / 13.0 / 2.8 / 2.8 / 13.0 / 5881.4 / 2.0 / 1.0 |  | 78.0 / 13.0 / 3.0 / 3.0 / 13.0 / 5879.9 / 2.0 / 1.0 |
| Puppet: the left hand's handle | 3.2 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.1 / 0.0 |  | 3.2 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.1 / 1.0 |
| scrubbing, Scene view only | 78.0 / 13.0 / 5.9 / 5.9 / 13.0 / 5890.4 / 2.0 / 1.0 |  | 89.9 / 13.0 / 7.4 / 7.4 / 13.0 / 5890.2 / 2.9 / 1.0 |
| the clip playing, Scene view only | 78.0 / 13.0 / 7.7 / 7.7 / 13.0 / 5887.9 / 2.0 / 1.0 |  | 91.0 / 13.0 / 9.1 / 9.1 / 13.0 / 5887.8 / 3.0 / 1.0 |
| scrubbing, Scene + Game view | 117.0 / 26.0 / 11.8 / 11.8 / 26.0 / 11780.7 / 2.0 / 2.0 |  | 128.9 / 26.0 / 14.7 / 14.7 / 26.0 / 11780.4 / 2.9 / 2.0 |
| the clip playing, Scene + Game view | 143.0 / 26.0 / 16.8 / 16.8 / 26.0 / 11776.5 / 4.0 / 2.0 |  | 156.0 / 26.0 / 18.8 / 18.8 / 26.0 / 11775.9 / 5.0 / 2.0 |
| Play with the springs | 78.0 / 26.0 / 6.0 / 6.0 / 13.0 / 4842.9 / 1.0 / 1.0 |  | 91.0 / 26.0 / 6.6 / 6.6 / 13.0 / 4844.7 / 2.0 / 1.0 |
| IK: the left hand's target moved | 3.2 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.1 / 0.0 |  | 78.0 / 13.0 / 0.7 / 0.7 / 13.0 / 5297.3 / 2.0 / 1.0 |
| IK: the left foot's target moved | 78.0 / 13.0 / 2.4 / 2.4 / 13.0 / 5859.3 / 2.0 / 1.0 |  | 78.0 / 13.0 / 2.4 / 2.4 / 13.0 / 5858.1 / 2.0 / 1.0 |
| IK: the target moved, Record on | 3.2 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.1 / 0.0 |  | 78.0 / 13.0 / 0.9 / 0.9 / 13.0 / 5370.1 / 2.0 / 1.0 |
| IK: the clip playing, Scene view only | 78.0 / 13.0 / 8.6 / 8.6 / 13.0 / 5888.4 / 2.0 / 1.0 |  | 91.0 / 13.0 / 9.1 / 9.1 / 13.0 / 5888.7 / 3.0 / 1.0 |
| a prop of the world moved |  | 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 1.0 / 1.0 | 52.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 1.0 / 1.0 |

## Pass 22: skinning once, and only what moved (round 469, task 0445)

The first fix round after round 468's table (its items 3 and 5, and part of 4): a skin keeps its cache key while nothing
under its character moved, reads only the bones its mesh has weights on, works in the character's space, and the views
that agree share one evaluated mesh (ADR 0124). The goal stays 16.7 ms a frame; this round does not reach it on a posed
frame - what is left is round 468's items 1 and 2 (meshes built whole and sent whole, round 470) and the world (471).

**How it was measured.** As round 468: the owner's machine, the build with Blender's libraries, 2026-11-10, each timed
piece under the watcher (compilers, linkers, test and stress runs, other editors, Unity and the Linux VM's load sampled
every 5 s), started after 120 s with none. The other pass that builds on this machine held its work for the pieces.

| piece | window | what the watcher saw |
|---|---|---|
| the check against round 468's baseline | 18:33:50 - 18:36:19 | nothing |
| the stress baseline (`posing`, `animation`), saved into `stress/results/baseline.md` | 18:40:25 - 18:42:58 | nothing |
| the check against the new baseline | 18:47:04 - 18:49:32 | nothing |
| the owner's avatar alone | 18:53:38 - 19:05:59 | nothing (the Linux VM at most 11 % of a core) |
| the avatar in the world | 21:56:01 - 22:16:37 | the Unity editor the bench's own scene opens start (4 samples, 21:56:11 - 21:57:38: the two headless runs); no sample during the windowed rows |

**Not measured, or not settled:**
- The first four pieces ran on the build before the upload-budget fix below; the last on the build with it. The fix
  changes which meshes wait while a scene first comes up, not a settled frame; the first four were not run again.
- The world alone, the cold run and main's build against the round's were not repeated (nothing in them is skinned).
- The settings rows on the owner's avatar in the owner's world, as in round 468: the stand-in's are the only ones.
- **The check against round 468's baseline: 0 findings** (43 rows still over their budget, every one faster or equal).
  **Against this round's own baseline it fails on one row**, a "clip playing" row again: Live Link with a client, 35.9 ms
  in the baseline run and 45.8 ms three minutes later, both quiet. The two rows of round 468 held this time. The same
  two states of a playing clip; round 472.
- On the owner's avatar alone the two "IK: the left hand's target" rows still move nothing in a window (4 ms), as in
  round 468.

### What changed in a frame (the owner's avatar alone, counts a frame)

| row | meshes skinned, 468 | 469 | skin keys hashed, 468 | 469 | kept without a walk, 469 |
|---|---|---|---|---|---|
| standing still | 0 | 0 | 15.6 | 0.4 | 14.5 |
| the whole avatar moved (its root selected) | 12.8 | 0 | 76.9 | 13.7 | 37.7 |
| FK: an upper leg turned | 13 | 4 | 78 | 13.9 | 55.1 |
| FK: the head turned | 13 | 8 | 78 | 14 | 59 |
| FK: the chest turned | 13 | 11 | 78 | 14 | 61.9 |
| IK: the left foot's target moved | 12.6 | 3.9 | 75.8 | 13.7 | 53.4 |
| scrubbing, Scene + Game view | 26 | 13 | 117 | 14.6 | 89.5 |
| the clip playing, Scene + Game view | 25.8 | 12.9 | 142.8 | 14.7 | 114.4 |
| Play with the springs | 26 | 23 | 78 | 26.7 | 48.3 |

A moved avatar is not skinned at all; a leg skins the 4 meshes with weights on it; a second view costs no second
deform. A mesh that moves is still hashed once a frame (13 to 14 keys for 13 meshes, where there were six a mesh). The
chest, a scrub and a playing clip move nearly every mesh, so they gain least: their cost is the meshes built and sent
whole. Play still deforms twice a frame (23): the springs move bones after the first evaluation - round 474.

### The stand-in (`blendity_stress --only posing`; in `stress/results/baseline.md`)

| row (a window on the card; ms a frame, the longest frame in brackets) | alone, 468 | alone, 469 | in the world, 468 | in the world, 469 |
|---|---|---|---|---|
| idle | 2.5 (3) | 1.8 (2) | 5.2 (25) | 4.1 (19) |
| orbiting the Scene view | 7.0 (7) | 3.4 (4) | 15.5 (17) | 10.8 (12) |
| the Rotate gizmo on the chest (FK) | 49.9 (52) | 36.0 (40) | 65.2 (70) | 46.7 (52) |
| the Move gizmo on the left hand's IK target | 48.4 (55) | 9.9 (11) | 66.5 (76) | 21.8 (24) |
| the Move gizmo on the left elbow's pole (the arm bent first) | 52.9 (60) | 9.8 (11) | 68.8 (73) | 23.6 (26) |
| a Puppet handle (the left hand, AutoPosing on) | 63.1 (68) | 50.1 (55) | 78.4 (83) | 68.4 (74) |
| G on the left hand's IK target | 55.8 (70) | 12.1 (14) | 75.5 (88) | 32.5 (36) |
| R on the chest (the Blender keymap) | 59.4 (63) | 41.7 (45) | 79.7 (83) | 62.7 (70) |
| a scrub on the Animation window's ruler, Scene + Game view | 93.6 (120) | 66.5 (87) | 123.0 (150) | 96.4 (125) |
| the clip playing, Scene + Game view | 42.1 (123) | 25.6 (86) | 82.4 (166) | 45.2 (126) |
| a scrub on the Animation window's ruler, Scene view only | 55.1 (75) | 46.9 (61) | 67.9 (104) | 63.2 (83) |
| the clip playing, Scene view only | 18.9 (68) | 18.4 (61) | 31.8 (86) | 21.4 (78) |
| Play with the springs | 86.7 (101) | 74.5 (85) | 107.9 (116) | 97.0 (107) |
| a prop moved with the Move gizmo | - | - | 15.5 (18) | 10.6 (12) |

The settings, on the stand-in in its world:

| row (a window on the card; ms a frame, the longest frame in brackets) | in the world, 468 | in the world, 469 |
| --- | --- | --- |
| Record on: the IK-target drag | 80.1 (90) | 38.4 (42) |
| Preview off: the IK-target drag | 69.4 (72) | 31.7 (45) |
| the Game view beside the Scene view: the IK-target drag | 67.6 (78) | 30.3 (34) |
| the Game view beside the Scene view: the clip playing (the Scene view alone unless the setting adds a view) | 89.8 (161) | 48.7 (127) |
| the Game view beside the Scene view and Other Views Follow Drags on: the IK-target drag | 139.6 (152) | 55.0 (66) |
| trails, onion skins and the zoetrope (Record on): the IK-target drag | 86.3 (120) | 45.7 (61) |
| trails, onion skins and the zoetrope (Record on): a scrub | 131.7 (183) | 104.0 (137) |
| Centre of Mass shown: the IK-target drag | 74.2 (86) | 31.1 (44) |
| Centre of Mass shown: the clip playing (the Scene view alone unless the setting adds a view) | 24.4 (88) | 25.8 (82) |
| the Avatar window open: the IK-target drag | 77.8 (96) | 34.9 (38) |
| the Avatar window open: the clip playing (the Scene view alone unless the setting adds a view) | 32.1 (85) | 31.2 (86) |
| the Inspector on the Armature: the clip playing (the Scene view alone unless the setting adds a view) | 22.2 (90) | 21.6 (81) |
| the Inspector on a skinned mesh: the clip playing (the Scene view alone unless the setting adds a view) | 22.0 (86) | 22.3 (80) |
| the Rigging window open (its Walk section): the IK-target drag | 75.4 (101) | 35.4 (52) |
| the Rigging window open (its Walk section): the clip playing (the Scene view alone unless the setting adds a view) | 22.3 (88) | 27.4 (86) |
| Realtime GI on, Lighting Updates Automatic: the IK-target drag | 104.1 (124) | 69.5 (71) |
| Realtime GI on, Lighting Updates Manual: the IK-target drag | 68.8 (76) | 20.1 (27) |
| Live Link with a client: the IK-target drag | 78.3 (85) | 31.6 (34) |
| Live Link with a client: the clip playing (the Scene view alone unless the setting adds a view) | 49.9 (99) | 35.9 (94) |
| surface snapping (Ctrl+Shift held): the IK-target drag | 73.3 (76) | 33.1 (35) |
| an F12 Live Preview: the IK-target drag | 78.5 (115) | 35.1 (54) |
| a path-traced view open (Camera Preview rendered, locked to the Main Camera): the IK-target drag | 850.6 (878) | 786.2 (800) |

### The owner's avatar and world (measured locally; `tools/bench_world.py --posing`)

Read from scratch copies; the two projects' file count, total size and newest change time were the same before and
after each run, and nothing of them is in the repository.

| row (a window on the card, ms a frame) | alone, 468 | alone, 469 | in the world, 468 | in the world, 469 |
|---|---|---|---|---|
| still: the Scene view | 3.8 | 3.9 | 7.9 | 8.5 |
| orbiting the Scene view | 3.9 | 3.9 | 9.6 | 7.9 |
| the whole avatar moved (its root selected) | 50.7 | 5.5 | 82.8 | 17.1 |
| FK: the chest turned | 51.2 | 38.5 | 81.1 | 61.9 |
| FK: an upper leg turned | 33.8 | 14.4 | 58.1 | 30.5 |
| FK: an upper arm turned | 3.9 | 4.1 | 9.0 | 9.4 |
| Puppet: the hips' handle | 56.4 | 46.8 | 90.6 | 70.7 |
| Puppet: the head's handle | 67.8 | 56.7 | 90.5 | 76.6 |
| Puppet: the left hand's handle | 4.2 | 4.0 | 8.7 | 9.4 |
| scrubbing, Scene view only | 75.5 | 65.0 | 103.9 | 87.1 |
| the clip playing, Scene view only | 77.6 | 69.2 | 105.5 | 94.4 |
| scrubbing, Scene + Game view | 140.4 | 66.9 | 173.7 | 95.0 |
| the clip playing, Scene + Game view | 161.2 | 73.2 | 191.8 | 104.2 |
| Play with the springs | 73.8 | 43.5 | 108.4 | 72.0 |
| IK: the left hand's target moved | 4.0 | 4.1 | 61.7 | 34.8 |
| IK: the left foot's target moved | 43.2 | 25.7 | 66.1 | 44.4 |
| IK: the target moved, Record on | 4.0 | 4.2 | 75.1 | 57.0 |
| IK: the clip playing, Scene view only | 81.2 | 71.2 | 110.2 | 97.8 |

The rows at 4 and 9 ms are the ones the avatar refuses or that do not move it (round 468's notes). No posed row of the
avatar in the world is under 16.7 ms yet: the whole avatar moved is 17.1 ms (it was 82.8), a leg 30.5 ms, the rest 44
to 104 ms.

### Also found: a posed mesh could wait for the card for ever

The first run of the avatar-in-the-world piece waited 40 minutes in "Play with the springs": after Play was entered one
mesh of the avatar was left waiting for the mesh upload budget on every frame (round 458: once a frame has spent 4 ms or
16 MB on meshes new to the card, the rest wait and are left out of the frame). A posed mesh that is built whole is a new
render mesh on every frame, so the last one in the list waited again each time: not drawn, and the run's "has everything
settled" never true. With a diagnostic build the row hung in 2 runs of 2 (`meshes waiting for the card 1 (queue 1)` for
6,000 frames); with the round's build before that, in 1 of 3; round 468's runs of the row finished. Fixed in this round:
an object the card has already shown is never left waiting again (`tests/test_gpu.cpp`, the round 469 test: 66
mesh-frames undrawn without the fix, 0 with it). After it the row ran 4 times of 4, and settles as soon as Play starts.

## Pass 22: a posed mesh follows in place (round 470, task 0446)

Round 469 left most of a posed avatar's meshes built again from nothing on every frame: a few corners changed which
neighbours they are smoothed with, the move in place was refused, and the whole build ran MikkTSpace. Round 470 gives
such a corner a render vertex of its own in place, works the quick tangents out around the moved faces only, sends
vertex ranges for meshes with several materials too, and makes the posed meshes exact again once the pose rests.

How these were taken: one machine, other sessions holding; each piece started after two minutes without foreign
work, with a watcher sampling every few seconds. The four stand-in pieces ran with no foreign sample. The owner's
avatar ran with the editor's own Linux VM probe at 26 to 35 % of one core on two samples, and the avatar in the world
with the bench's own Unity (it prepares the comparison) for the first minute - both let pass and listed, as in
rounds 468 and 469. Two earlier tries of these pieces were ended by a Blendity started from elsewhere and are not
used.

### The owner's avatar and world (measured locally; `tools/bench_world.py --posing`)

| row (a window on the card, ms a frame) | alone, round 469 | alone, round 470 | in the world, round 469 | in the world, round 470 |
|---|---|---|---|---|
| still: the Scene view | 3.9 | 3.8 | 8.5 | 8.7 |
| orbiting the Scene view | 3.9 | 4.2 | 7.9 | 9.9 |
| the whole avatar moved (its root selected) | 5.5 | 6.0 | 17.1 | 15.9 |
| FK: the chest turned | 38.5 | 28.5 | 61.9 | 47.2 |
| FK: an upper leg turned | 14.4 | 12.3 | 30.5 | 25.3 |
| FK: an upper arm turned | 4.1 | 4.0 | 9.4 | 8.3 |
| Puppet: the hips' handle | 46.8 | 34.2 | 70.7 | 56.0 |
| Puppet: the head's handle | 56.7 | 34.5 | 76.6 | 55.3 |
| Puppet: the left hand's handle | 4.0 | 4.0 | 9.4 | 8.0 |
| scrubbing, Scene view only | 65.0 | 32.9 | 87.1 | 53.3 |
| the clip playing, Scene view only | 69.2 | 33.0 | 94.4 | 52.2 |
| scrubbing, Scene + Game view | 66.9 | 35.0 | 95.0 | 52.3 |
| the clip playing, Scene + Game view | 73.2 | 35.6 | 104.2 | 51.0 |
| Play with the springs | 43.5 | 26.9 | 72.0 | 46.4 |
| IK: the left hand's target moved | 4.1 | 4.2 | 34.8 | 26.6 |
| IK: the left foot's target moved | 25.7 | 12.0 | 44.4 | 26.1 |
| IK: the target moved, Record on | 4.2 | 4.0 | 57.0 | 43.9 |
| IK: the clip playing, Scene view only | 71.2 | 33.6 | 97.8 | 53.1 |

What a frame did (the avatar alone, a frame's mean):

| row | meshes built whole, 469 -> 470 | corners split in place | upload KB, 469 -> 470 | meshes sent in ranges, 469 -> 470 |
|---|---|---|---|---|
| FK: the chest turned | 3.0 -> 0 | 21.6 | 5,099 -> 5,356 | 1.0 -> 1.0 of 11 |
| FK: an upper leg turned | 1.6 -> 0 | 5.3 | 2,676 -> 1,433 | 0.2 -> 1.3 of 4 |
| scrubbing, Scene view only | 6.0 -> 0 | 48.5 | 5,652 -> 5,990 | 0.1 -> 0 of 12.7 |
| the clip playing, Scene + Game view | 7.8 -> 0 | 1.7 | 5,884 -> 6,125 | 0 -> 0 of 12.9 |
| Play with the springs | 16.7 -> 0.1 | 125.8 | 1,804 -> 6,603 | 0 -> 0 of 13 |
| IK: the left hand's target moved | 1.1 -> 0 | 6.6 | 2,923 -> 1,604 | 0.4 -> 2.8 of 3.9 |
| IK: the left foot's target moved | 1.8 -> 0 | 5.9 | 2,654 -> 1,469 | 0.1 -> 1.2 of 3.9 |

- **Reached:** the chest turned at most 30 ms (28.5) and a scrub at most 40 ms (32.9); no mesh built whole and no
  MikkTSpace on a posed frame.
- **Not reached: the uploads at half.** The chest turned 6.6 -> 6.7 ms of uploads, a scrub 13.7 -> 10.8 ms. A chest
  turn, a scrub and a played clip move most of every mesh they touch; above a quarter of a mesh's faces the whole
  normals and tangents passes run (measured: they are not slower than the kept-state ones there) and the mesh goes to
  the card whole. Ranges are sent where a small part of a large mesh moves: the IK rows here, and a finger in the
  `gpu` test (under 1 KB of 892 KB). The bench has no finger row; which meshes of the chest row are over the quarter
  was read from the counts, not checked mesh by mesh.
- **Round 469's Play row was too kind.** Its run on the avatar alone was taken before that round's own fix to the
  upload budget: in Play 3 of 13 moved meshes reached the card a frame (1,804 KB), the others were not drawn. Round
  470's 26.9 ms draws all 13 (6,603 KB), so the gain on that row is larger than 43.5 -> 26.9 reads. The same holds
  for 469's "IK: the clip playing" row (9 of 12.9 sent).
- No posed row in the owner's world reaches 16.7 ms. What is left there is the world's own frame (round 471) and,
  on the avatar, normals, uploads and the shape-key hashes (rounds 472 to 474).

### The stand-in (`blendity_stress --only posing`; in `stress/results/baseline.md`)

Against `main`'s build (round 469 with its upload fix), taken in the same hour. Round 469's saved baseline is not
the comparison: it was taken before the upload fix, when the stand-in's outline shells - a new mesh on every posed
frame - were put off by the budget and not drawn (the chest row sent 15.2 meshes a frame then, 19 now).

| row (a window on the card; ms a frame, the longest frame in brackets) | alone, main | alone, round 470 | in the world, main | in the world, round 470 |
|---|---|---|---|---|
| idle | 1.8 (2) | 1.7 (2) | 3.5 (18) | 3.9 (18) |
| orbiting the Scene view | 3.3 (4) | 3.3 (4) | 10.7 (12) | 10.9 (13) |
| the Rotate gizmo on the chest (FK) | 35.0 (38) | 35.4 (37) | 42.2 (44) | 43.2 (48) |
| the Move gizmo on the left hand's IK target | 9.4 (11) | 9.8 (10) | 16.2 (20) | 20.1 (24) |
| the Move gizmo on the left elbow's pole (the arm bent first) | 10.1 (12) | 9.3 (13) | 20.8 (22) | 23.2 (26) |
| a Puppet handle (the left hand, AutoPosing on) | 50.8 (57) | 50.4 (58) | 64.7 (81) | 69.5 (84) |
| G on the left hand's IK target | 12.2 (14) | 12.3 (14) | 29.0 (31) | 29.4 (32) |
| R on the chest (the Blender keymap) | 41.3 (44) | 41.7 (45) | 60.3 (64) | 60.6 (65) |
| a scrub on the Animation window's ruler, Scene + Game view | 68.7 (89) | 67.8 (89) | 94.5 (128) | 93.8 (124) |
| the clip playing, Scene + Game view | 31.0 (89) | 17.7 (89) | 42.0 (119) | 42.1 (119) |
| a scrub on the Animation window's ruler, Scene view only | 46.6 (60) | 47.2 (63) | 62.5 (92) | 61.7 (88) |
| the clip playing, Scene view only | 17.8 (58) | 18.4 (62) | 18.9 (78) | 18.8 (77) |
| Play with the springs | 82.5 (91) | 82.1 (89) | 106.1 (113) | 106.3 (112) |
| a prop moved with the Move gizmo | - | - | 10.0 (13) | 10.9 (17) |

- **No gain on the stand-in.** The counts of `main` and the round are the same on every row (the chest row: 10
  meshes moved in place, 9 outline shells built whole, 19 meshes and 7,422 KB sent, 0 corners split): the stand-in's
  body meshes were already moved in place, and what it builds whole on a posed frame is its outline shells (7.8 ms on
  the chest row, 19.0 ms in Play). Outline shells moved in place are not done; the owner's avatar has none, so they
  rank by the stand-in alone. Round 474 lists them.
- **Rows that swing.** "The Move gizmo on the left hand's IK target" in the world read 16.2 ms on `main`'s build and
  21.1, 20.1 and (the check) 17.2 ms on the round's, with the same counts and the same upload bytes each time; the
  difference is all in the card's own path (7.7 to 12.3 ms). Round 469's baseline had it at 21.8. "The clip playing,
  Scene + Game view" alone read 31.0 on `main` and 17.7 on the round the same way. The `--check` findings of this
  round are world rows that read 1.2 to 1.3 times another run of the same build; the counts were compared on the
  IK-target row only.

### At rest

Once nothing has changed for two frames, with no step pending and no button held, two posed meshes a frame are
built whole again (vertices shared anew, MikkTSpace). Counted in the tests: the first settle on the second frame at
rest, at most two a frame, tangents and vertex counts a fresh build's afterwards. The cost of those frames was not
timed apart on the avatar: its 13 meshes take seven frames, each with two whole builds in it.

## Pass 22: the world stays kept while a character moves (round 471, task 0447)

Measured first: the card's own parts now have names in the posing rows. In the owner's world a posed frame's card
path is 10 to 15 ms: the render call 6 to 10 (g-buffer 2.5 to 3.7, lighting 1.2 to 2, copies and wait 1 to 3.6), the
instance array made again 2 to 3, the see-through triangles about 2; the scene hash and the draw items are under
1.5 ms together. So round 471 keeps the instance array and the see-through lists by object and leaves the hash and
the draw items as they are (ADR 0125).

Round 470's build against round 471's, one after the other on a quiet machine. The owner's avatar in the owner's
world is measured locally (a window on the card, ms a frame):

| row | round 470 | round 471 |
|---|---|---|
| still: the Scene view | 8.7 | 5.7 |
| orbiting the Scene view | 9.9 | 9.5 |
| a prop of the world moved | 10.0 | 8.6 |
| the whole avatar moved | 15.9 | 11.1 |
| FK: the chest turned | 47.2 | 38.3 |
| FK: an upper leg turned | 25.3 | 23.3 |
| IK: the left hand's target moved | 26.6 | 23.4 |
| IK: the left foot's target moved | 26.1 | 22.2 |
| scrubbing, Scene view only | 53.3 | 50.0 |
| the clip playing, Scene + Game view | 51.0 | 48.9 |
| Play with the springs | 46.4 | 44.3 |

The stand-in in its world (`blendity_stress --only perf`, ms a frame, the longest frame in brackets):

| row | round 470 | round 471 |
|---|---|---|
| the Move gizmo on the left hand's IK target | 21.0 (23) | 14.1 (19) |
| the Move gizmo on the left elbow's pole | 23.5 (26) | 16.8 (19) |
| G on the left hand's IK target | 30.3 (34) | 21.8 (25) |
| R on the chest | 61.5 (67) | 49.9 (55) |
| the Rotate gizmo on the chest (FK) | 43.5 (52) | 41.9 (49) |
| a Puppet handle | 70.6 (88) | 61.6 (77) |
| a prop moved with the Move gizmo | 10.7 (13) | 7.7 (8) |
| idle | 3.5 (18) | 4.7 (20) |

Not reached: posing in the world at what posing alone costs (the chest: 28.5 ms alone in round 470, 38.3 in the
world now). What is left of the world's share is the card drawing it and presenting. A row is good to about a
fifth: the same build against its own baseline minutes later flagged 5 rows 20 to 35 % slower, and the bench's
headless rows moved 6 to 8 ms either way between its two settings, which is why the windowed rows are the ones
tabled.

## Pass 23: rooms (round 478)

Round 478 lets a Blockout piece be a room (its shape the air, with walls, a floor and a ceiling) and adds Intersect
pieces. The question for the numbers: does a building made of rooms cost what the same building made of boxes and
hollows costs, and is it the same mesh? `blendity_stress --only blockout`, release builds, this machine (AMD Ryzen 9
5900XT, 32 threads), 2026-11-11 03:39-03:44 with nothing else building or running (the other passes held; the
machine at 1 % before the runs). `interior N` is round 476's building; `interior rooms N` is the same building from
room pieces and door cuts - 36 Merge rooms and 28 doors for `interior 100`, 64 pieces against 100.

| ms from a door moving until the mesh can be drawn | exact (Manifold) | grid, cell 0.2 m | grid, cell 0.1 m | grid, cell 0.05 m |
|---|---|---|---|---|
| `interior 100`, with Blender's libraries | 12.0 | 13.3 | 40.9 | 191 (over) |
| `interior rooms 100`, with the libraries | **10.7** | 13.4 | **41.9** | 193 (over) |
| `interior 100`, dependency-free | - | 15.1 | 48.7 | 191 (over) |
| `interior rooms 100`, dependency-free | - | 14.8 | **46.1** | 186 (over) |
| `interior 400`, with the libraries | 38.2 | 46.7 | 183 | 710 |
| `interior rooms 400`, with the libraries | 37.0 | 46.0 | 177 | 714 |
| `interior 400`, dependency-free | - | 52.1 | 183 | 741 |
| `interior rooms 400`, dependency-free | - | 51.5 | 182 | 729 |

| `interior 100` from rooms against from box pairs | faces (boxes / rooms) | points | volume m3 | pieces | verdict |
|---|---|---|---|---|---|
| exact (Manifold) | 392 / 392 | 520 / 520 | 407.9124 / 407.9124 | 100 / 64 | same |
| grid, cell 0.1 m, both builds | 392 / 392 | 520 / 520 | 407.9124 / 407.9124 | 100 / 64 | same |

| sweep, 2,000 arrangements a kind | built | pieces skipped | refused | problems | with small faces on top of others | with faces of no area | unresolved places |
|---|---|---|---|---|---|---|---|
| exact, boxes on a 0.25 m grid | 2000 | 0 | 0 | 0 | 0 | 2 | 3 |
| exact, the same boxes turned as a whole | 2000 | 0 | 0 | 0 | 0 | 6 | 6 |
| exact, any pieces | 2000 | 936 | 0 | 0 | 1 | 45 | 113 |
| exact, rooms and Intersect pieces | 2000 | 567 | 0 | 0 | 52 | 68 | 292 |
| grid 0.08 m, boxes on a 0.25 m grid | 2000 | 0 | 0 | 0 | 2 | 1 | 80 |
| grid 0.08 m, the same boxes turned as a whole | 2000 | 0 | 0 | 0 | 43 | 13 | 14904 |
| grid 0.08 m, any pieces | 2000 | 936 | 0 | 0 | 185 | 59 | 56945 |
| grid 0.08 m, rooms and Intersect pieces | 2000 | 567 | 0 | 0 | 12 | 13 | 6594 |

- **A building of rooms costs what the building of box pairs costs** - the same solids in the kernel, a third fewer
  pieces to keep - and is the same mesh to the face and the point on both paths.
- **The new sweep kind** puts rooms on the 0.25 m grid - Merge and Keep, open-topped, without thickness, with walls
  thicker than the room, round ones - among boxes that add, subtract and intersect, some unusable or unevenly scaled.
  No arrangement has two flat faces on each other or is refused. With Manifold 68 of 2,000 keep a face of no area
  and 52 a small face on a neighbour: those looked at were cylinder rooms and rooms of no thickness whose sides
  share a plane at an angle with another piece's (the "hair" of round 476). Not chased further this round.
- **The grid's older rows moved by a hair** (boxes turned 42 / 12 -> 43 / 13 arrangements, 14,895 -> 14,904
  unresolved places; any pieces 56 -> 59 with a face of no area): the walk that names a crossing's side picks another
  of several ends at one place. The exact path's older rows are round 476's to the count.
- **The live row** (round 477's, measured again): a frame 2.8 ms at the median and 3.1 to 3.2 ms at worst with the
  libraries, 110 landings in 120 frames; 1.0 ms and 9.3 to 9.6 ms without, 31 to 34 landings; no build on the
  main thread. The 45.6 ms frame seen once in round 477 did not come back in these two runs.

## Pass 23: handles (round 479)

Round 479 adds handles on the selected piece and the Room tool. Neither builds: a drag changes one component a frame
and round 477's worker follows. The question: does a frame with the handles' hit test, snapping and drawing in it
stay a frame, and does the mesh follow a dragged face as it follows a moved door? `blendity_stress --only blockout`,
release builds, this machine (AMD Ryzen 9 5900XT, 32 threads), 2026-11-11 08:32-08:38 with nothing else building or
running (the other passes held). Real mouse events through `step_frame_headless`, one every 16.7 ms for 120 frames,
workers on, in `interior 100`.

| live, 120 frames | frame median ms | frame worst ms | move to landing median ms | slowest landing ms | landings | main-thread builds |
|---|---|---|---|---|---|---|
| a door moved, with Blender's libraries (round 477's row) | 2.82 | 4.41 | 2.87 | 44.7 | 110 | 0 |
| a face handle dragged, with the libraries | **2.90** | 3.33 | 2.95 | 73.3 | 108 | 0 |
| a door moved, dependency-free | 1.03 | 8.63 | 47.1 | 86.1 | 33 | 0 |
| a face handle dragged, dependency-free | **1.27** | 10.09 | 47.4 | 112.4 | 33 | 0 |

- **A dragged face costs what a moved door costs**: the handles add about 0.1 to 0.2 ms to a frame; the mesh is 3 ms
  behind the mouse with Manifold and one grid build (47 ms) behind without.
- **The row holds Ctrl.** Its first form dragged with snapping on: the face then stays on one grid line for most
  frames, nothing changes and nothing builds, and a landing timed from the first of those mouse moves read 65 to
  80 ms with one of 315 ms. That was the row, not the editor.
- The kernel's rows and the sweep are round 478's to the count.

## Pass 24: a bake on every ticked card, in batches that keep a card working (round 487)

Generate Lighting's gather on the owner's two cards, an RTX 4070 SUPER (12 GB) and an RTX 3060 Ti (8 GB). SideRail in
a scratch copy: 820,031 texels, 1024 gather samples, the build with Blender's libraries, a quiet machine, three runs
each after a warm-up that is not counted.

| SideRail's lightmaps | Run 1 | Run 2 | Run 3 | The gather (wall) | The cards' own clocks |
|---|---|---|---|---|---|
| Before: one card, batches of 8192 texels | 37.7 s | 39.1 s | 36.6 s | 30.2 s in 101 batches | 4070 SUPER 28.4 s |
| First build: both cards, batches of 8192 texels shared | 41.1 s | 40.9 s | 39.7 s | 32.3 s in 101 batches | 4070 SUPER 25.4 s (76 %), 3060 Ti 24.7 s (24 %) |
| Now: one card, batches by its speed | 17.7 s | 17.5 s | 17.8 s | 11.7 s in 15 batches | 4070 SUPER 10.2 s |
| Now: both cards, batches by their speeds | 16.2 s | 16.2 s | 16.5 s | 10.2 s in 12 batches | 4070 SUPER 7.4 s (71 %), 3060 Ti 7.7 s (29 %) |

(The gather columns of the first two rows are from single runs made while finding the cause, not from the timed
three.)

What the second row showed: with 8192 texels a batch a card's time hardly depends on how many of them it is given
(three quarters of the batches' texels took the 4070 SUPER 25.4 s, all of them 28.4 s) - it waits for the longest
paths of each small dispatch. Batches of fixed sizes, one card, the same bake, single runs: 8192 texels 28.4 s on the
card's clock, 32,768 10.4 s, 65,536 9.2 s, 131,072 8.3 s, 262,144 8.0 s, the whole bake in one 7.7 s. So a card's
batch grows from about 8 million paths by what it returned in the last call, to at most 131,072 texels (a bake's
step, and so Cancel, stays under about two seconds).

Making the cards ready (opening them, building the scene, sending it) is 1.4 s for one card and 1.9 s for two, the
scene built once and sent to both at once.

The lightmap pages of every run of the last two rows are byte for byte the same file: a texel's random sequence is its
place in the bake, whichever card gathers it and however the bake is cut into batches. They are not the pages of the
first two rows (there a texel's sequence was its place in its batch): the same samples, other directions.

## CI: the four required checks (round 492, task 0468)

How long a pull request waits for `windows`, `linux`, `macos` and `linux-sanitizers` (GitHub's hosted runners;
minutes from the jobs' own times). Before: a run of `main`'s workflow on 2026-11-11, 2,157 tests. After: pull
request #383's first run, 2,161 tests, no compiler cache yet (ADR 0133).

| Check | Before | After | Its parts after |
|---|---|---|---|
| windows | about 48 | about 26 | build 15.7 (was 31), then tests 10.0 beside stress 7.6 |
| linux | about 27 | about 18 | build 8.4, then tests 8.9 beside stress 9.1 |
| macos | about 21 | about 13 | build 6.4, then tests 6.8 beside stress 5.3 |
| linux-sanitizers | about 106 | about 36 | build 21.8 (was 27), then six shards: 11.5, 13.7, 10.3, 12.0, 9.8, 9.5 |

The whole run: 36 minutes, started once a push (before: about 106 minutes, started twice). The sanitizer check is
now its build plus its slowest shard; the build is the larger part, and the one the compiler cache is for. What
would cut Windows further: linking the three programs at once, or the tests and the editor as two build jobs.

## Pass 22: Record, scrubbing and the Animation window (round 472, task 0448)

Measured first, from round 471's runs (the owner's avatar in the owner's world, 275 bones keyed): Record cost 10.5 ms
a frame and wrote the whole clip out as text once a frame; on a scrub the clip's sampling and apply were 1.4 ms and
the Animation window 1.5 to 1.9 ms; the constraints 0.2 ms a frame (46 to 92 walks by name), under the 0.3 ms line
the task set for building the rig registry - it is not built. On the stand-in the hand was drawn up to 16.5 mm behind
its IK target.

The owner's avatar in the owner's world, measured locally (a window on the card, ms a frame). Before: round 471's
run of 2026-11-11; after: round 472 on main e978001a, 2026-11-12, the machine quiet but for the bench's own Unity
import and Linux probe:

| part of a frame | round 471 | round 472 |
|---|---|---|
| Record, an IK target dragged: `record` | 10.54 | 0.85 |
| ... clip serialisations a frame | 1 | 0 |
| a scrub, Scene view only: `clip` (sampling) | 0.64 | 0.05 |
| ... `anim apply` | 0.77 | 0.17 |
| ... `window animation` | 1.49 | 0.41 |
| a scrub, Scene + Game view: `window animation` | 1.90 | 0.67 |
| the clip playing: `clip` + `anim apply` | 1.35 | 0.19 |
| an IK target dragged: `constraints` (the second solve) | 0.24 | 0.48 |
| ... walks by name a frame | 46 | 92 |

| row | round 471 | round 472 |
|---|---|---|
| IK: the target moved, Record on | 41.3 | 25.3 |
| IK: the left hand's target moved | 23.4 | 23.7 |
| IK: the left foot's target moved | 22.2 | 23.2 |
| scrubbing, Scene view only | 50.0 | 49.4 |
| scrubbing, Scene + Game view | 47.4 | 47.3 |
| the clip playing, Scene view only | 49.8 | 50.0 |
| the clip playing, Scene + Game view | 48.9 | 47.9 |
| FK: the chest turned | 38.3 | 41.8 |
| Puppet: the hips' handle | 55.3 | 56.2 |
| still: the Scene view | 5.7 | 6.6 |
| a prop of the world moved | 8.6 | 11.2 |

Read with care: the two runs are a day apart and `main` took Pass 23's and Pass 24's rounds in between, so the rows
this round does not touch (the last four) show what a day and those rounds move, not this round. Rows are good to
about a fifth.

**Not reached:** a scrub or a playing clip at what the pose costs. What this round removed is 2.3 ms of a 50 ms
frame; the rest is the meshes moved in place, their normals and uploads, and the card (rounds 469 to 471's ground,
and round 474's for Play).

The stand-in (`blendity_stress --only posing`, `--only animation`), main e978001a against round 472 one after the
other on a quiet machine:

| | main | round 472 |
|---|---|---|
| the hand behind its IK target during a drag (35 frames) | up to 16.512 mm, on 30 frames | 0.000 mm, on 0 frames |
| `AnimationClip::find`, a 201-track clip (ms) | 0.7436 (over its budget) | 0.0092 |
| a scrub, Scene + Game view, alone / in the world | 68.3 / 88.2 | 68.1 / 88.5 |
| a scrub, Scene view only, alone / in the world | 46.8 / 59.4 | 46.1 / 59.4 |
| the Move gizmo on the left hand's IK target, alone / in the world | 9.5 / 14.6 | 9.5 / 14.6 |
| G on the left hand's IK target, alone / in the world | 12.3 / 20.0 | 12.2 / 20.6 |
| a Puppet handle, alone / in the world | 50.3 / 60.5 | 54.6 / 62.4 |

The stand-in's rows for a playing clip are not steady enough to compare: "the clip playing, Scene + Game view, alone"
read 20.4, 16.7, 30.5 and 30.4 ms in four runs of this night, two builds, and the check of round 472 against its own
baseline flags four such rows. The saved baseline is round 472's.

## Pass 22: the pose solver on a pose buffer (round 473, task 0449)

What a Puppet drag frame did before: the whole start pose into the scene, the joint list built again, then 32 to 92
iterations that each wrote two transforms per bone into the scene. Round 473 solves on a buffer and writes each
changed joint once.

The stand-in (`blendity_stress --only posing`), round 472's build against round 473's, one after the other on a
quiet machine (a window on the card, ms a frame):

| a Puppet handle dragged (the left hand, AutoPosing on) | round 472 | round 473 |
|---|---|---|
| the solver | 1.95 | 1.11 |
| the solve with what is around it (`autoposing`) | 2.07 | 1.28 |
| the Puppet controls' part of the frame | 3.56 | 2.87 |
| scene writes by the solver a frame | two a bone an iteration, 31 iterations | 44.5 |
| the frame, alone | 50.3 | 55.5 |
| the frame, in its world | 63.4 | 57.9 |
| the first Puppet drag, its longest frame | 102.8 | 110.1 |

**Not reached:** "dragging a Puppet handle costs about what turning one bone costs". The solve was 2 ms of a 50 ms
frame; the frame is the whole body moving - skinning, normals, uploads - as when the chest is turned (34.9 ms alone).
The frame rows moved by less than a row is good for (about a fifth), in both directions. The first drag's longest
frame is still over 100 ms: the body model on a job was not built.

**No early exit.** The pose a drag reaches depends on the whole schedule of iterations: ended at 24 of 32, bones are
up to 122 mm and 15 degrees from where they end today; at 16, up to 323 mm; at 8, up to 515 mm (ten drags on the test
rig). So the iteration count stays (30.9 a frame on the stand-in, as before).

The owner's avatar, measured locally. Its arms carry support bones and were not found before; now Puppet Posing has
its hand handles: the left hand's handle dragged costs 49.7 ms a frame headless (the solver 2.6 ms, 30.9 iterations,
219 scene writes a frame). The solver's part for the hips' handle is unchanged (4.65 -> 4.91 ms): on about 200
joints an iteration is the arithmetic per joint, which the buffer does not change.

**Not measured:** the owner's avatar in the owner's world against round 472. On 2026-11-12 Unity's batch runs ended
with exit 198 (no licence: "Access token is unavailable"), so the world was imported without Unity's lightmaps and
the avatar without Unity's part numbers - another scene than round 472's run drew. In that state neither build
steps a spring chain in Play (round 472's build was run again to check: 0 chains as well), so the rows that differ
are the import's, not this round's. The piece is to be run again once Unity has its licence.

## Pass 22: Play with the springs, pins and trails (round 474, task 0450)

Measured first, on the stand-in with round 473's build: a part was built only when it cost over 0.3 ms a frame or sat
over its budget. Play with the springs built 20 render meshes whole on every frame; a playing clip builds none. The
cause was the scene's own physics step, which asked every mesh for its bounds before the springs had moved the pose.

The stand-in (`blendity_stress --only posing`), round 473's build against round 474's, one after the other on a
quiet machine (a window on the card; ms a frame, the longest frame in brackets):

| row | alone, 473 | alone, 474 | in the world, 473 | in the world, 474 |
|---|---|---|---|---|
| Play with the springs | 82.3 (93) | 44.5 (61) | 101.5 (108) | 69.8 (81) |
| the clip playing, Scene + Game view | 35.9 (88) | 36.2 (91) | 39.5 (114) | 39.4 (114) |
| a Puppet handle (the left hand, AutoPosing on) | 52.4 (59) | 52.6 (63) | 61.5 (79) | 62.0 (84) |
| the Move gizmo on the left hand's IK target | 10.1 (11) | 10.1 (13) | 16.6 (24) | 17.9 (22) |

| Play with the springs, alone: where the frame went (ms a frame) | round 473 | round 474 |
|---|---|---|
| evaluations a frame (a count) | 27.0 | 10.9 |
| meshes moved in place (normals and tangents in it) | 13.2 | 8.2 |
| tangents built whole | 5.3 | 0.0 |
| mesh uploads | 28.1 | 17.0 |
| the interface's part, which held the physics step | 18.9 | 5.0 |
| the springs' own step | 4.7 | 3.8 |

| once-only costs (ms; budget 100) | round 473 | round 474 |
|---|---|---|
| entering Play | 83.5 | 70.6 |
| the first Preview on | 79.0 | 76.2 |
| the first Record on | 69.0 | 66.6 |
| the first Puppet drag, its longest frame | 104.4 | 103.2 |
| AutoPhysics (budget 50) | 58.9 | 58.5 |

The drag with trails, onion skins and the zoetrope on (Record on, in the world): 31.8 -> 28.7 ms a frame, its trail
part 2.16 -> 2.10 ms. That is no change a row can show: the bench keys on every frame of the drag, and the saving is
for an edit of one key in a long clip.

Not reached: Play with the springs is still over its budget; with a rigid body in the scene's own physics the meshes
are built whole as before; trails still pose the live scene to sample.

The owner's avatar in the owner's world (measured locally), round 472's run against round 474's - rounds 473 and 474
together, both with Unity signed in (round 473's own run had no Unity licence and is not comparable):

| row (a window on the card, ms a frame) | round 472 | round 474 |
|---|---|---|
| Play with the springs | 45.5 | 45.0 |
| Puppet: the hips' handle | 56.2 | 52.5 |
| Puppet: the head's handle | 55.5 | 52.2 |
| FK: the chest turned | 41.8 | 40.9 |
| the clip playing, Scene view only | 50.0 | 50.3 |
| IK: the target moved, Record on | 25.3 | 25.0 |

Headless, Play with the springs reads 67.7 -> 55.0 ms there. The avatar's Play frame in a window did not change: its
frame is the card's work and presenting (g-buffer, lighting and presenting 33 of 45 ms).

## Pass 22 in one table (round 475, task 0451)

Before: round 468's baseline (the pass's first build). After: round 474's build, the pass's last (round 475 changes a
lesson's text only), taken in one quiet session on 2026-11-12. The stand-in is `blendity_stress --only posing`
(292 bones, 15 skinned meshes, about 140,000 triangles; "in the world" stands it in the world stand-in). The goal is
16.7 ms a frame with the views on the card; ADR 0105's budgets are 50 ms for an operation and 100 ms for a once-only
cost. A row is good to about a fifth. The tables hold the card's rows of the avatar alone and in its world; the
CPU rows, the at-rest rows and the micro rows are in `stress/results/baseline.md` as they were. The world alone, on
the card: orbiting 9.1 -> 8.4 ms, a prop moved 8.4 -> 5.4 ms (both met).

| row (a window on the card; ms a frame, the longest frame in brackets) | alone, round 468 | alone, round 474 | 16.7 ms | in the world, round 468 | in the world, round 474 | 16.7 ms |
|---|---|---|---|---|---|---|
| idle | 2.5 (3) | 1.8 (3) | met | 5.2 (25) | 4.6 (20) | met |
| orbiting the Scene view | 7.0 (7) | 3.3 (4) | met | 15.5 (17) | 10.4 (12) | met |
| the Rotate gizmo on the chest (FK) | 49.9 (52) | 35.3 (38) | not met | 65.2 (70) | 39.7 (41) | not met |
| the Move gizmo on the left hand's IK target | 48.4 (55) | 10.1 (13) | met | 66.5 (76) | 17.9 (22) | not met |
| the Move gizmo on the left elbow's pole (the arm bent first) | 52.9 (60) | 10.9 (13) | met | 68.8 (73) | 19.6 (22) | not met |
| a Puppet handle (the left hand, AutoPosing on) | 63.1 (68) | 52.6 (63) | not met | 78.4 (83) | 62.0 (84) | not met |
| G on the left hand's IK target | 55.8 (70) | 12.9 (15) | met | 75.5 (88) | 24.7 (30) | not met |
| R on the chest (the Blender keymap) | 59.4 (63) | 44.1 (48) | not met | 79.7 (83) | 61.0 (66) | not met |
| a scrub on the Animation window's ruler, Scene + Game view | 93.6 (120) | 70.0 (94) | not met | 123.0 (150) | 90.9 (124) | not met |
| the clip playing, Scene + Game view | 42.1 (123) | 36.2 (91) | not met | 82.4 (166) | 39.4 (114) | not met |
| a scrub on the Animation window's ruler, Scene view only | 55.1 (75) | 46.4 (63) | not met | 67.9 (104) | 59.9 (83) | not met |
| the clip playing, Scene view only | 18.9 (68) | 28.1 (60) | not met | 31.8 (86) | 36.0 (75) | not met |
| Play with the springs | 86.7 (101) | 44.5 (61) | not met | 107.9 (116) | 69.8 (81) | not met |
| a prop moved with the Move gizmo | - | - | - | 15.5 (18) | 7.1 (8) | met |

"The clip playing" rows mean frames over a clip keyed at 24 a second, so some frames pose nothing; the Scene-view-only
row reads one of two values from run to run (18.9 or 28.1 ms alone) and is not a regression.

| in the world, with | on | round 468 | round 474 | 16.7 ms |
|---|---|---|---|---|
| Record on | the IK-target drag | 80.1 (90) | 27.5 (37) | not met |
| Preview off | the IK-target drag | 69.4 (72) | 26.4 (31) | not met |
| the Game view beside the Scene view | the IK-target drag | 67.6 (78) | 27.4 (31) | not met |
| the Game view beside the Scene view | the clip playing (the Scene view alone unless the setting adds a view) | 89.8 (161) | 42.5 (134) | not met |
| the Game view beside the Scene view and Other Views Follow Drags on | the IK-target drag | 139.6 (152) | 45.6 (58) | not met |
| trails, onion skins and the zoetrope (Record on) | the IK-target drag | 86.3 (120) | 28.7 (32) | not met |
| trails, onion skins and the zoetrope (Record on) | a scrub | 131.7 (183) | 98.1 (151) | not met |
| Centre of Mass shown | the IK-target drag | 74.2 (86) | 30.0 (41) | not met |
| Centre of Mass shown | the clip playing (the Scene view alone unless the setting adds a view) | 24.4 (88) | 22.3 (82) | not met |
| the Avatar window open | the IK-target drag | 77.8 (96) | 29.6 (38) | not met |
| the Avatar window open | the clip playing (the Scene view alone unless the setting adds a view) | 32.1 (85) | 36.1 (76) | not met |
| the Inspector on the Armature | the clip playing (the Scene view alone unless the setting adds a view) | 22.2 (90) | 36.4 (76) | not met |
| the Inspector on a skinned mesh | the clip playing (the Scene view alone unless the setting adds a view) | 22.0 (86) | 36.8 (77) | not met |
| the Rigging window open (its Walk section) | the IK-target drag | 75.4 (101) | 27.9 (34) | not met |
| the Rigging window open (its Walk section) | the clip playing (the Scene view alone unless the setting adds a view) | 22.3 (88) | 37.5 (82) | not met |
| Realtime GI on, Lighting Updates Automatic | the IK-target drag | 104.1 (124) | 70.1 (73) | not met |
| Realtime GI on, Lighting Updates Manual | the IK-target drag | 68.8 (76) | 18.9 (38) | not met |
| Live Link with a client | the IK-target drag | 78.3 (85) | 31.9 (36) | not met |
| Live Link with a client | the clip playing (the Scene view alone unless the setting adds a view) | 49.9 (99) | 40.0 (88) | not met |
| surface snapping (Ctrl+Shift held) | the IK-target drag | 73.3 (76) | 29.3 (32) | not met |
| an F12 Live Preview | the IK-target drag | 78.5 (115) | 30.4 (48) | not met |
| a path-traced view open (Camera Preview rendered, locked to the Main Camera) | the IK-target drag | 850.6 (878) | 829.2 (969) | not met |

| once-only costs and operations (ms) | round 468 | round 474 | budget | |
|---|---|---|---|---|
| the first posed frame after the avatar is built (one bone turned, one frame) | 56.4 | 46.0 | 100.0 | met |
| the second posed frame (one bone turned, one frame) | 43.7 | 34.9 | 100.0 | met |
| the first Puppet drag, its press frame | 4.7 | 3.1 | 100.0 | met |
| the first Puppet drag, its first move frame | 2.5 | 1.7 | 100.0 | met |
| the first Puppet drag, its longest frame (the body model, the rig analysis, the pose prior) | 103.7 | 103.2 | 100.0 | not met |
| the second Puppet drag, its press frame | 5.3 | 3.4 | 100.0 | met |
| the second Puppet drag, its first move frame | 2.8 | 1.8 | 100.0 | met |
| the second Puppet drag, its longest frame | 66.6 | 69.1 | 100.0 | met |
| the first Preview on (the command and its frame) | 110.3 | 76.2 | 100.0 | met |
| the first Record on (the command and its frame) | 99.8 | 66.6 | 100.0 | met |
| entering Play (the command and its frame) | 97.2 | 70.6 | 100.0 | met |
| leaving Play (the command and its frame) | 10.7 | 5.1 | 100.0 | met |
| Walk Cycle (walk cycle) | 31.1 | 27.6 | 50.0 | met |
| Retarget the clip onto a second rig (anim retarget Humanoid) | 40.4 | 10.7 | 50.0 | met |
| AutoPhysics (body physics) | 86.0 | 58.5 | 50.0 | not met |
| the ragdoll (body ragdoll show) | 42.3 | 12.4 | 50.0 | met |
| FK / IK switch (autopose fk larm) | 3.3 | 2.7 | 50.0 | met |
| FK / IK switch back (autopose ik larm) | 3.3 | 2.6 | 50.0 | met |
| Match IK to FK (autopose match larm) | 3.2 | 2.5 | 50.0 | met |

### Does the world matter?
Round 468: yes - 15 to 20 ms on a gizmo drag or a Puppet handle, 13 on a scrub or a clip in the Scene view, 21 to
40 where the Game view or Play drew it too (the world's instances were gathered again each frame the character
moved). Round 474: the world adds what its own picture costs on the card - 4 to 9 ms on a gizmo drag or a Puppet
handle (IK target 10.1 -> 17.9 ms, chest 35.3 -> 39.7, Puppet 52.6 -> 62.0), 12 to 17 on G and R, 8 to 14 on a scrub
or a clip in the Scene view, 3 on the clip with the Game view beside it, 21 to 25 on a scrub with both views and in
Play (44.5 -> 69.8).

### The frame's parts, before and after
Parts nest and overlap; they are not added up. "scene view" or "game view" is the whole view, "gpu path" the card's
share of it, "mesh uploads" the moved meshes sent to the card, "in place" positions, normals and tangents written into
the kept render meshes, "render meshes built whole" what could not follow in place (the outline shells).

| an FK drag (the Rotate gizmo on the chest), alone: the frame's parts (ms, nested, not to add up) | round 468 | round 474 |
|---|---|---|
| scene view | 47.76 | 33.43 |
| draw items | 25.07 | 18.82 |
| gpu path | 13.28 | 12.30 |
| instances | 12.12 | 11.21 |
| mesh uploads | 11.92 | 11.05 |
| render meshes built whole | 10.53 | 7.85 |
| in place | 8.23 | 8.33 |
| skin keys | 6.40 | 0.21 |
| overlays | 4.71 | 1.32 |

| an IK drag (the left hand's target), alone: the frame's parts (ms, nested, not to add up) | round 468 | round 474 |
|---|---|---|
| scene view | 44.84 | 8.24 |
| draw items | 20.60 | 3.44 |
| gpu path | 14.31 | 3.64 |
| instances | 12.78 | 2.63 |
| mesh uploads | 12.55 | 2.58 |
| render meshes built whole | 10.69 | 1.49 |
| skin keys | 6.54 | 0.18 |
| overlays | 4.87 | 0.33 |
| evaluations | 3.80 | 0.23 |

| a Puppet drag (the left hand), alone: the frame's parts (ms, nested, not to add up) | round 468 | round 474 |
|---|---|---|
| scene view | 56.81 | 47.46 |
| draw items | 27.44 | 24.59 |
| gpu path | 19.90 | 20.06 |
| instances | 16.08 | 17.83 |
| mesh uploads | 15.87 | 17.62 |
| in place | 10.72 | 11.08 |
| render meshes built whole | 10.40 | 10.04 |
| skin keys | 6.35 | 0.18 |
| normals | 4.86 | 4.84 |

| a scrub, Scene view only, alone: the frame's parts (ms, nested, not to add up) | round 468 | round 474 |
|---|---|---|
| scene view | 49.78 | 42.49 |
| draw items | 22.35 | 19.32 |
| gpu path | 21.19 | 20.97 |
| instances | 17.89 | 17.75 |
| mesh uploads | 17.65 | 17.59 |
| in place | 8.69 | 8.64 |
| render meshes built whole | 8.52 | 7.99 |
| skin keys | 5.39 | 0.18 |
| normals | 3.94 | 3.75 |

| a played clip, Scene view only, alone: the frame's parts (ms, nested, not to add up) | round 468 | round 474 |
|---|---|---|
| scene view | 15.53 | 25.73 |
| gpu path | 6.30 | 12.72 |
| draw items | 6.65 | 11.57 |
| instances | 5.31 | 10.77 |
| mesh uploads | 5.24 | 10.67 |
| in place | 2.59 | 5.18 |
| render meshes built whole | 2.52 | 4.77 |
| ui | 3.41 | 2.42 |
| normals | 1.19 | 2.23 |

| Play with the springs, alone: the frame's parts (ms, nested, not to add up) | round 468 | round 474 |
|---|---|---|
| game view | 64.77 | 39.52 |
| draw items | 41.44 | 19.51 |
| in place | 26.96 | 8.18 |
| ui | 21.91 | 4.98 |
| gpu path | 19.52 | 19.26 |
| instances | 17.71 | 17.13 |
| mesh uploads | 17.48 | 16.96 |
| normals | 11.92 | 3.62 |
| render meshes built whole | 10.80 | 7.45 |

| an FK drag (the Rotate gizmo on the chest), in the world: the frame's parts (ms, nested, not to add up) | round 468 | round 474 |
|---|---|---|
| scene view | 62.06 | 36.91 |
| draw items | 25.83 | 18.97 |
| gpu path | 24.57 | 14.72 |
| instances | 15.11 | 11.53 |
| mesh uploads | 14.03 | 11.15 |
| render meshes built whole | 10.72 | 7.73 |
| in place | 8.40 | 8.25 |
| skin keys | 6.57 | 0.21 |
| overlays | 5.04 | 1.57 |

| an IK drag (the left hand's target), in the world: the frame's parts (ms, nested, not to add up) | round 468 | round 474 |
|---|---|---|
| scene view | 61.71 | 15.24 |
| gpu path | 31.04 | 9.47 |
| draw items | 19.97 | 3.70 |
| instances | 17.56 | 3.36 |
| mesh uploads | 16.60 | 3.08 |
| render meshes built whole | 10.18 | 1.45 |
| skin keys | 6.17 | 0.18 |
| card render call | - | 5.41 |
| overlays | 4.69 | 0.53 |

| a Puppet drag (the left hand), in the world: the frame's parts (ms, nested, not to add up) | round 468 | round 474 |
|---|---|---|
| scene view | 70.83 | 55.40 |
| gpu path | 33.57 | 26.98 |
| draw items | 26.58 | 24.77 |
| instances | 16.56 | 19.30 |
| mesh uploads | 15.64 | 18.84 |
| in place | 10.46 | 11.03 |
| render meshes built whole | 9.77 | 9.95 |
| card render call | - | 6.88 |
| skin keys | 6.14 | 0.18 |

| a scrub, Scene view only, in the world: the frame's parts (ms, nested, not to add up) | round 468 | round 474 |
|---|---|---|
| scene view | 60.85 | 54.56 |
| gpu path | 33.00 | 32.26 |
| draw items | 21.20 | 19.54 |
| instances | 17.27 | 18.85 |
| mesh uploads | 16.44 | 18.50 |
| card render call | - | 12.47 |
| in place | 8.22 | 8.66 |
| render meshes built whole | 7.97 | 7.79 |
| card lighting | - | 7.46 |

| a played clip, Scene view only, in the world: the frame's parts (ms, nested, not to add up) | round 468 | round 474 |
|---|---|---|
| scene view | 26.85 | 32.59 |
| gpu path | 14.16 | 18.88 |
| draw items | 9.21 | 11.80 |
| instances | 7.66 | 10.97 |
| mesh uploads | 7.30 | 10.76 |
| card render call | - | 7.59 |
| in place | 3.58 | 5.21 |
| ui | 4.92 | 3.36 |
| render meshes built whole | 3.44 | 4.81 |

| Play with the springs, in the world: the frame's parts (ms, nested, not to add up) | round 468 | round 474 |
|---|---|---|
| game view | 85.46 | 63.64 |
| draw items | 40.50 | 22.29 |
| gpu path | 39.63 | 39.71 |
| in place | 26.19 | 9.08 |
| ui | 22.40 | 6.17 |
| instances | 16.50 | 20.17 |
| mesh uploads | 15.54 | 19.75 |
| card render call | - | 18.85 |
| card lighting | - | 13.77 |

### The owner's content (measured locally)
The owner's avatar in the owner's world, round 468's run against round 474's (both with Unity's lightmaps and part
numbers):

| the owner's avatar in the owner's world (a window on the card, ms a frame) | round 468 | round 474 | 16.7 ms |
|---|---|---|---|
| still: the Scene view | 7.9 | 6.3 | met |
| orbiting the Scene view | 9.6 | 9.2 | met |
| a prop of the world moved | 19.5 | 11.7 | met |
| the whole avatar moved (its root selected) | 82.8 | 11.5 | met |
| FK: the chest turned | 81.1 | 40.9 | not met |
| FK: an upper leg turned | 58.1 | 21.6 | not met |
| FK: an upper arm turned | 9.0 | 21.7 | not met |
| Puppet: the hips' handle | 90.6 | 52.5 | not met |
| Puppet: the head's handle | 90.5 | 52.2 | not met |
| Puppet: the left hand's handle | 8.7 | 6.4 | not met (the row did not drag: see below) |
| scrubbing, Scene view only | 103.9 | 50.0 | not met |
| the clip playing, Scene view only | 105.5 | 50.3 | not met |
| scrubbing, Scene + Game view | 173.7 | 47.4 | not met |
| the clip playing, Scene + Game view | 191.8 | 51.8 | not met |
| Play with the springs | 108.4 | 45.0 | not met |
| IK: the left hand's target moved | 61.7 | 23.9 | not met |
| IK: the left foot's target moved | 66.1 | 22.6 | not met |
| IK: the target moved, Record on | 75.1 | 25.0 | not met |
| IK: the clip playing, Scene view only | 110.2 | 50.7 | not met |

"FK: an upper arm turned" did not drag in round 468's window run (9.0 ms is a still frame's time). "Puppet: the left
hand's handle" drags in neither window run; the handle exists since round 473 and headless its drag is 50.3 ms a
frame: not met.

The owner's avatar alone:

| the owner's avatar alone (a window on the card, ms a frame) | round 468 | round 474 | 16.7 ms |
|---|---|---|---|
| still: the Scene view | 3.8 | 3.9 | met |
| orbiting the Scene view | 3.9 | 3.7 | met |
| the whole avatar moved (its root selected) | 50.7 | 5.7 | met |
| FK: the chest turned | 51.2 | 28.6 | not met |
| FK: an upper leg turned | 33.8 | 12.0 | met |
| FK: an upper arm turned | 3.9 | 11.4 | met |
| Puppet: the hips' handle | 56.4 | 32.3 | not met |
| Puppet: the head's handle | 67.8 | 33.4 | not met |
| Puppet: the left hand's handle | 4.2 | 32.5 | not met |
| scrubbing, Scene view only | 75.5 | 31.7 | not met |
| the clip playing, Scene view only | 77.6 | 32.5 | not met |
| scrubbing, Scene + Game view | 140.4 | 33.4 | not met |
| the clip playing, Scene + Game view | 161.2 | 34.1 | not met |
| Play with the springs | 73.8 | 26.8 | not met |
| IK: the left hand's target moved | 4.0 | 3.8 | met |
| IK: the left foot's target moved | 43.2 | 12.2 | met |
| IK: the target moved, Record on | 4.0 | 4.5 | met |
| IK: the clip playing, Scene view only | 81.2 | 33.3 | not met |

Rows that read a still frame's time (about 4 ms) did not drag in that window run and say nothing: the left hand's IK
target with and without Record in both rounds, the upper arm and the left hand's Puppet handle in round 468. The leg's
rows stand for an IK drag: 43.2 -> 12.2 ms.

The owner's world alone:

| the owner's world alone (a window on the card, ms a frame) | round 468 | round 474 | 16.7 ms |
|---|---|---|---|
| still: the Scene view | 8.3 | 5.2 | met |
| orbiting the Scene view | 8.2 | 7.2 | met |
| a prop of the world moved | 12.3 | 5.8 | met |

### What is left, and the options
A whole-body frame on the stand-in alone (the chest turned 35.3 ms, a Puppet handle 52.6 ms, a scrub 46.4 ms),
except where a row names another setup:

| what is left in the frame | ms | option | what it would save (an estimate from the parts, not measured) |
|---|---|---|---|
| the moved meshes sent to the card whole (19 to 26 a frame) | 11 to 18 | skinning on the card: the card deforms the rest mesh from the bone matrices; nothing is sent but the matrices | all of it |
| positions, normals and tangents moved on the CPU | 8 to 11 | the same: normals and tangents come from the skinned frame on the card | all of it on frames nothing asks the CPU for the shape; picking, bounds, snapping, the path tracer and exports ask on demand |
| outline shells built whole | 7 to 10 | shells follow in place like their meshes (a round or two), or are drawn from the card's skinned mesh | 6 to 9 |
| the card's own picture (g-buffer, lighting, presenting): 1 to 2 alone; 7 to 12 on the stand-in in its world; about 33 of the 45 to 52 on the owner's avatar in the owner's world, in a window | 1 to 33 | a cheaper view while posing: outlines, shadows or probes off while the mouse is down - changes the picture during a drag | nothing alone; a part of the 7 to 12 and of the 33, not measured: which of the three is switched off decides it, and one headless run with each off would say |
| a second view of the character (the Game view beside the Scene view) | 24 on a scrub | one window's redraw at a time (Pass 19's open item), or the second view at half rate while dragging | up to the 24 |
| the full-body solver and the Puppet controls | 2.5 | none proposed: an early exit changes the pose (round 473) | - |
| the springs' own step in Play | 3.8 | its three scans of the scene from a kept list; the step on a job | 2 to 3 |

With skinning on the card and the shells in place, the estimate for a whole-body frame alone is 8 to 15 ms (from 35
to 53; what the card spends deforming is not in it); skinning on the card alone leaves 16 to 24 ms, and no other
single option brings it under 16.7 ms. On the owner's avatar in the owner's world a window frame is mostly the
card's picture, so there the cheaper view (or a faster picture) weighs as much as the skinning. The IK drags are met alone (10 to 13 ms) and
miss in the world by 1 to 8 ms: there the cheaper view or the shells would do.

Still over an ADR 0105 budget: the first Puppet drag's longest frame (103 ms against 100: the body model, built on
the frame; a job would take it off), AutoPhysics (58 ms against 50), the scrub with trails, onion skins and the
zoetrope (98 ms a frame), and the drag beside a path-traced view (829 ms: the path tracer restarts on every pose).

## Pass 23: more shapes (round 480)

Round 480 adds wedges, stairs, arches, outlines pulled up and meshes as pieces. The questions for the numbers: what do
the shapes of several solids cost a building, what does a mesh piece cost, and do hostile arrangements of them leave
a sound mesh? `blendity_stress --only blockout`, release builds, this machine (AMD Ryzen 9 5900XT, 32 threads),
2026-11-11 23:50-23:55 with nothing else building or running. `interior 100 + stairs + arch` is round 476's building
with a flight of stairs and an arch in it; `interior rooms 100 + a 10k-face mesh` is round 478's with a 10,000-face
mesh as one more piece.

| ms from a piece moving until the mesh can be drawn | exact (Manifold) | grid, cell 0.2 m | grid, cell 0.1 m | grid, cell 0.05 m |
|---|---|---|---|---|
| `interior 100`, with Blender's libraries | 11.6 | 13.2 | 41.9 | 183 (over) |
| `interior 100 + stairs + arch`, with the libraries | **15.6** | 13.6 | **41.7** | 184 (over) |
| `interior rooms 100 + a 10k-face mesh`, with the libraries | **72.7** | 35.8 | 60.4 | 207 |
| `interior 100`, dependency-free | - | 15.6 | 48.2 | 198 (over) |
| `interior 100 + stairs + arch`, dependency-free | - | 14.9 | **48.0** | 195 (over) |
| `interior rooms 100 + a 10k-face mesh`, dependency-free | - | 44.1 | 68.0 | 218 |

Of the mesh row's 72.7 ms on the exact path 16.6 ms make the solids (the mesh's triangles), 33.1 ms are Manifold and
10.2 ms the render mesh of the 16,704 faces that come out; on the grid the mesh costs 8 ms to make and the result is
as coarse as the cell (897 faces at 0.2 m).

| live, `interior 100` in the editor, 120 frames | frame median ms | frame worst ms | move to landing, median ms | worst ms | landings |
|---|---|---|---|---|---|
| a door moved every frame, with the libraries | 2.87 | 3.38 | 2.93 | 37.2 | 110 |
| a face handle dragged, with the libraries | 2.97 | 3.27 | 3.03 | 80.3 | 109 |
| a door moved every frame, dependency-free | 0.98 | 10.5 | 47.7 | 89.1 | 31 |
| a face handle dragged, dependency-free | 1.18 | 10.7 | 48.5 | 103 | 30 |

| sweep, 2,000 arrangements a kind | pieces skipped | refused | problems | with small faces on others | with flat faces meeting at a ridge | with faces of no area | unresolved places |
|---|---|---|---|---|---|---|---|
| exact, wedges, stairs, arches and outlines | 738 | 0 | **0** (see below) | 165 | **2** | 96 | 405 |
| exact, hostile meshes among boxes, rooms and wedges | 1,805 | 0 | **0** | 183 | 0 | 122 | 352 |
| grid 0.08 m, wedges, stairs, arches and outlines | 738 | 0 | **0** | 26 | 0 | 48 | 158,703 |
| grid 0.08 m, hostile meshes among boxes, rooms and wedges | 346 | 0 | **0** | 123 | 0 | 31 | 13,200 |

The eight older rows are 0 problems as before, with 0 in the new column, and their other counts are the same to
the number. The timed rows are of 2026-11-11 on main `d03f3f4c`; the sweep's rows are of the rerun on main
`e978001a` with the judge as it is now (the kernel's files are the same in both).

**What changed in the judge, and what did not change in the kernel.** The timed run's exact row of the new shapes
read 2 problems - seeds 475 and 1337, "flat faces on top of each other". Both are a flat side against a round room's
wall, an outline of 256 points, along the ridge between two facets 1.4 degrees apart:

- **seed 475:** a stairs' side touches the ridge. The ridge is a float's rounding past the side at one end (a
  millionth of a metre) and on it at the other; a needle of the side 2.5 m long and 0.18 mm wide is left, back to
  back with the two facets - a closed crack a micron thick.
- **seed 1337:** a cutter's end is 0.04 mm short of the ridge. That is the pieces' own numbers, not rounding: the
  room's inner outline is mitred, 0.5 m x (1 / cos(pi / 256) - 1) = 0.038 mm past its circle. A skin of wall 0.04 mm
  thick and 3.1 mm wide is left between the cutter's end and the facets.

Both meshes are closed and are what was asked for; neither is a doubled wall. The check for faces on top of each
other takes two back-to-back faces for one plane within a hundred-thousandth of the result's size and names these
pairs because the strip stays inside that distance; the two planes are 0.7 degrees apart and cross in a line. The
judge (`meet_at_a_ridge`, `stress/stress_blockout.inc`) now sets such a pair apart when all of this holds: the two
faces are back to back; each is flat to that distance and 0.1 mm wide or more (so the angle is the planes' own and
not the rounding of a needle's corners); their planes are 5e-3 (0.3 degrees) or more apart. At that angle the check
itself cannot name a strip wider than four thousandths of the size (2 cm of a 5 m result). Pairs that look the same
way - a pocket or a doubled skin - and two faces of one plane are problems as before. The set-apart pairs have a
column of their own. A kernel pass that snaps a round piece's corners onto another piece's flat side within the
tolerance would close seed 475's crack; it is not in this round (it would move every row, and seed 1337's skin is
eight tolerances thick - how rooms are offset, not a defect).

The exact path skips more mesh pieces than the grid (1,805 against 346): a mesh Manifold refuses is skipped by name
there, and the grid takes it.

## Pass 23: the goal on a whole interior (round 483, task 0459)
Timed 2026-11-13 13:47, alone on the machine (AMD64, 32 threads, RTX 4070 SUPER), the section's bench rows
(`BLENDITY_BLOCKOUT_BENCH=1 blendity_stress --only blockout`; the whole section at 12:22, before the L room moved 0.1 m), with
Blender's libraries / without. `benchscene blockout`: 100 pieces, 16,438 faces; `benchscene blockout 400`: 400 pieces,
18,222 faces. A drag is 600 frames, one every 16.7 ms; a frame is the main thread's whole `step_frame_headless`; a
landing is timed from the first move whose mesh had not yet been shown. The goal: no frame over 16.7 ms, the mesh
within 100 ms.

| drag | frame median ms | 1 % slowest ms | worst ms | frames a second, 1 % low | move to mesh median ms | worst ms | landings | verdict |
|---|---|---|---|---|---|---|---|---|
| libraries, 100 pieces, a door slid | 1.91 | 17.57 | 20.20 | 56.9 | 32.85 | 60.37 | 245 | OVER (the frame) |
| libraries, 100 pieces, a face handle | 1.64 | 16.36 | 17.18 | 60.0 | 32.70 | 92.64 | 237 | OVER (the frame) |
| libraries, 400 pieces, a door slid | 2.05 | 20.35 | 21.06 | 49.1 | 65.25 | 112.60 | 123 | OVER (the frame) |
| libraries, 400 pieces, a face handle | 1.78 | 19.50 | 19.98 | 51.3 | 65.08 | 143.99 | 124 | OVER (the frame) |
| no libraries, 100 pieces, a door slid | 1.72 | 21.70 | 26.57 | 46.1 | 33.43 | 75.40 | 202 | OVER (the frame) |
| no libraries, 100 pieces, a face handle | 1.36 | 21.05 | 26.53 | 47.5 | 33.10 | 105.54 | 202 | OVER (the frame) |
| no libraries, 400 pieces, a door slid | 1.87 | 28.87 | 36.85 | 34.6 | 159.94 | 208.79 | 56 | OVER (both) |
| no libraries, 400 pieces, a face handle | 1.61 | 27.88 | 33.42 | 35.9 | 159.54 | 250.80 | 56 | OVER (both) |

No kernel call ran on the main thread in any row. The old test interior (`interior 100`, 392 faces) in the 12:22 run:
frame median 3.0 ms, worst 4.7 ms with the libraries (ok); 1.1 / 9.4 ms without, its mesh in 48 ms. The slow frames
are those that first draw a newly landed mesh of 16 to 18 thousand faces (read from the code, not profiled). The 14
robustness sweeps (28,000 + 1,000 arrangements) are the same as round 482's row for row: 0 refused, 0 problems.

## Round 504: the performance survey's sections

`blendity_stress --only image_edit | sculpt_paint | sequencer | importers | unity_export | asset_windows | cold_first_use`
(named-only; `--quick` for the smallest size). Their numbers and the ranked list are `docs/perf/sweep-504.md`.

## Round 508: the image editor's heavy sliders, sculpting 500k faces, the bake's pages

The four blur-based filters (Clarity, Dehaze, Sharpen, Noise Reduction) redid their whole filter each slider move although the
blur does not depend on the amount: their parts are kept per step (`FilterKeep`), the blur's vertical pass runs in blocks over
the job threads, and Dehaze's airlight is a histogram's bin sorted, not the plane. Sliders 30 - 51 -> 10.1 - 10.4 ms (Noise
Reduction 18.3). Opening a 4096 x 4096 picture: the decode on a worker, 181 -> 33 ms. A sculpt dab on 500k faces scanned the
whole mesh for what moved, made every face's normals and the whole box again; it now tells the render mesh what it moved
(`Mesh::note_moved`): 19.6 - 20.6 -> 15.4 - 16.6 ms on CPU views, 6 - 8 ms on the card. A finished bake's lightmap pages go to
the card before it lands (ADR 0140): the landing frame 78 -> 41 ms at 4.19 M texels, 28 -> 19 ms at 0.26 M.

## Pass 25: the speed survey and what it fixed (rounds 504, 506-508, 511)

Pass 25's speed stream timed every part of the program that had no row, ranked what a user would notice by how far a row
is over its ADR 0105 budget (the ratio) times how often it is met, and fixed from the top. The ranked list, with the
machine and the method, is `docs/perf/sweep-504.md` (tables in `sweep-504-tables.md`); round 506's Scene view tables are
`sweep-506-scene-views.md`. The budgets: 16.7 ms for a live drag, scroll or typed letter; 50 ms for a frame while a job
runs; 100 ms for the one frame an indivisible operation lands in; a single call that blocks the window for over 100 ms is
OVER whatever it is.

The "after the fixing round" column is the number the fixing round reported (one run on its own, named in its CHANGELOG
entry). The "Round 511" column is round 511's timed run of the whole suite on a tree holding every open round, in a quiet
window; the tables of that run, its method and the regression checks are `docs/perf/verify-511.md`, and they are not
repeated here. A cell it has no number for says so.

### The survey's new sections (round 504)

Seven named-only stress sections in `stress/stress_survey.inc` (`blendity_stress --only <name>`, `--quick` for the smallest
size), all in `tools/perf_suite.py`'s default sections: `image_edit`, `sculpt_paint`, `sequencer`, `importers`,
`unity_export`, `asset_windows`, `cold_first_use`; round 506 added `scene_views` (50,000 and 10,000 cubes on the card,
six actions, each off / on / off again). One timed run of all 23 sections took 28 minutes. Most of what was newly timed
is inside its budget: the sequencer (scrub and play at 32 strips: 2 ms), the History window, the command palette (a
letter under 3 ms), the Materials window at 2,000 materials, texture, weight and mask paint, the VRM and PMX imports
(landing frames 12-88 ms) and every cold first use but the Render window's.

### What each round fixed, by the survey's ranked line

| Line | What the user sees | Before (the fixing round's own measurement) | After the fixing round | Round 511 (joined tree, timed) | Budget |
|---|---|---|---|---|---|
| 1 (round 506) | Scene view of 50,000 cubes on the card, camera orbiting, Shaded, windowed app | 32.6 - 39.8 ms a frame | 9.6 - 10.2 ms | 12.0 ms (ok) | 16.7 ms |
| 1 (round 506) | The same, Solid shading | 53.6 ms | 18.0 ms (over by 1.3 ms) | 15.3 ms (ok) | 16.7 ms |
| 1 (round 506) | A Scene view and a Game view both drawn, 50,000 cubes | 121.4 ms | 77.2 ms (OVER) | 81.6 ms (OVER) | 16.7 ms |
| 1 (round 506) | One object moved every frame, 50,000 cubes | 243.3 ms | 206.1 ms (OVER; not slower was the criterion) | 216.7 ms (OVER; still not slower than the 243.3 before) | 16.7 ms |
| 1 (round 506) | 10,000 cubes: orbit Shaded / Solid / both views / a drag | 6.9 / 9.0 / 25.1 / 46.2 ms | 3.7 / 3.4 / 18.4 / 39.6 ms | not re-timed in round 511 (`verify-511.md` has no 10,000-cube rows) | 16.7 ms |
| 4 (round 508) | Dragging Clarity, Dehaze, Sharpen in the Editing window | 30 - 51 ms the slider's longest frame | 10.1 - 10.4 ms (Noise Reduction 18.3 ms) | 10.2 / 9.9 / 10.5 ms (ok); Noise Reduction 18.1 / 19.4 ms (OVER, as before) | 16.7 ms |
| 15 (round 508) | Opening a 4096 x 4096 picture in the Editing window | the frame 181 ms (decode 152 ms) | the frame 33 ms (decode on a worker) | 30.4 ms (ok) | 100 ms |
| 5 (round 508) | Sculpting a 500k-face mesh, a working frame, CPU views | 19.6 - 20.6 ms | 15.4 - 16.6 ms (6 - 8 ms on the card) | 15.0 - 19.2 ms (at the edge: 6 - 7 of 10 brushes ok); card views 5.9 - 7.7 ms (ok) | 16.7 ms |
| 9 (round 508) | The frame a finished bake lands in (lightmap pages to the card) | 78 ms at 4.19 M texels, 28 ms at 0.26 M | 41 ms, 19 ms | 33.8 ms at 4.19 M texels (ok); 0.26 M not re-timed in round 511 | 100 ms |
| 6 (round 507) | A Unity scene's import, the one call | 1,000 objects 247 ms, 10,000 objects 1.74 s | a third to a quarter of that; 111 ms at 1,000 objects, 533 ms at 10,000 (still over; the parse and the build in slices are a round of their own) | 104 / 493 ms with the index kept, 174 / 565 ms the first import (OVER) | 100 ms (250 ms for the first import) |
| 7 (round 507) | `export unitypackage` | threw `bad allocation` on nested folders; the folder walk on the main thread | fixed; the walk on the worker, the call 0.4 - 0.9 ms (100 objects) | 0.2 ms (ok) | no call over 100 ms |
| 8 (round 507) | `budget pc` | SideRail 10 s in one call (on record) | counted on a worker, the call returns at once (101 objects: 1.1 ms); SideRail not re-measured | the call 0.8 ms (ok); SideRail not re-timed in round 511 | no call over 100 ms |
| 10 (round 507) | A render to video's frames | the longest frame 181 ms (the start frame alone) | start frame 349 ms - 2.3 s (first use), steady frames median 2.0 ms and longest 6.2 ms warm | steady frames 1.9 ms median, 7.0 ms longest; start frame 185 ms; end 24 ms (ok, start frame named) | 50 ms a frame |

How the rounds moved each number:
- **Round 506, the Scene view's kept work.** What the CPU did for every object every frame and did not change is kept while
  the scene holds (ADR 0115's change counter): the card's per-instance buffers, the lights and probes, the instances' key,
  the draw-item list, the refusal check, Solid's item list and the Hierarchy's rows. Each keep turned off alone over the
  Shaded orbit is worth: the lights 7.6 ms, the card's buffers 5.6, the refusal check 3.4, the item copy 1.2, the
  instance key 1.0. Two keeps that did not move the frame by 0.5 ms were taken out again.
- **Round 507, landing frames.** `export unitypackage`'s folder walk and `budget pc`'s count run on a worker; a bake's
  files are moved by a job of their own; a Unity import asks the library once a GUID and keeps the GUID index while
  Assets is unchanged.
- **Round 508.** The four blur-based filters keep what they work out from their input, the blur's vertical pass goes by
  blocks of 64 columns, Dehaze's airlight is a histogram's bin, a picture opens on a worker; a sculpt dab says which
  vertices it moved (`Mesh::note_moved`) so the render mesh's scan, bounds and retriangulation walk those and not the
  mesh; a finished bake's pages go to the card before it lands (ADR 0140).

### Rows round 504 saw move against the baseline (not over a budget)

`perf_suite.py` reported 11 rows more than 20 % slower than `stress/results/baseline.md`, on one run each: Scene save of a
393k-vertex mesh (10.8 -> 22.6 ms), Subdivide 2 levels on the 50k sphere, the longest frame (3.1 -> 12.1 ms), opening the
10,000 cubes' scene (1.0 -> 8.3 ms), fbx / obj export of the 50k sphere (3.4 / 3.0 -> 7.1 / 4.3 ms), F12 rasterized on 400
spheres (3.5 -> 5.1 ms), moving an object with glass / transparent materials in Solid and Shaded (12.35 -> 19.68 ms and
13.00 -> 16.44 ms), and with toon materials (8.98 -> 11.11 ms).
Round 511 ran the whole suite again (49 findings against the old baseline) and each section with one again in two more
quiet windows, on the joined tree, on main, on main + #412 alone and with round 506's keeps off (`verify-511.md`,
"Regressions"). None is a regression from the open rounds. Save / open / export of the bench scenes (4.3 - 11.5 ms, all
under 21 ms against 50) are the same on main: merged rounds, not a regression of note. Imports of the 50k sphere (2 - 7 ms)
and F12 path traced on the CPU (7.2 ms against 3.0) are noise-sized and under budget. The three card rows of moving an
object (toon, glass in Solid, camera filters on the Main Camera) give one of two levels from run to run on the same build,
main included (toon 4.9 or 12 ms, glass in Solid 15.9 or 20 ms), so a single run cannot call them a regression; a quiet
repeat of `editor_render` is the open item.

### What is left over budget (confirmed on round 511's joined tree)

- The Scene view with both a Scene and a Game view at 50,000 cubes (77 ms) and with an object moved every frame (206 ms):
  their cost is the work per object that changes, not the kept work (round 511: 81.6 ms and 216.7 ms against 16.7).
- Solid shading's orbit at 50,000 cubes is no longer over: 15.3 ms in round 511 (Shaded 12.0).
- Noise Reduction's slider (18.1 - 19.4 ms against 16.7) and the four filters' whole-picture results at 4096 (111 - 325 ms,
  one call on the main thread for an export).
- A Unity scene's import at 10,000 objects (493 ms with the index kept, 565 ms the first import, against 250; 1,000
  objects 104 / 174 against 100): the parse on a worker, then the objects made in slices.
- Posing a whole body (35 - 53 ms; Pass 22's open decision: skinning on the card), outside this pass.
- Blockout's kernel at 100 interior pieces (180 - 187 ms a build, Pass 23b's) and Enter Edit Mode on the 500k sphere
  (round 511: 94 - 100 ms against 100, at the edge, CPU views only; the Blockout kernel's builds 182 - 196 ms).
- Sculpting 500k faces on the CPU views (15.0 - 19.2 ms; 3 - 4 of 10 brushes over, at the edge; card views 5.9 - 7.7 ms) and
  a render to video's start frame (185 ms against 100; steady frames 1.9 ms).
- The Render window's first open (182 ms), the Textures window's first open at 2,000 textures (273 ms), an MMD motion of
  30,000 keys (347 - 355 ms), a Godot scene of 10,000 nodes (180 ms) and a colour mask's whole-picture result at 4096
  (109 ms), none taken up in this pass.
- The whole suite's count of rows over budget: 51 against the old baseline and 51 in the new one (`verify-511.md`: "51 rows
  over as before"); round 504's count for the rows outside this pass was posing 41, Blockout 8, Edit Mode entry 1. The
  rows Pass 25 fixed (the Scene view orbit, the image sliders, the picture open, the bake landing, `export unitypackage`,
  `budget pc`) are ok in round 511; the rows still over are listed above. Round 511 gives no split of the 51 by section,
  so none is given here.

## Round 511: Pass 25's verify

The whole suite again on a merge of every open round, and the survey's ranked list before / after:
`docs/perf/verify-511.md`. The new `stress/results/baseline.md` is that run's. The rows still over budget are listed
there with their cause and owner; three card rows while dragging (toon, glass in Solid, camera filters) give one of two
levels from run to run on the same build and want a quiet repeat before anyone calls them a regression.

## Pass 27: Blender 5.3's features timed (round 544)

The hub's batched timed window, 2026-11-17 06:31 - 06:43, on the tree joining every Pass 27 round; the logs in the
notes folder's `pass27-timed/`, the detail in `docs/perf/verify-544.md`.

| Row | Result | Budget |
|---|---|---|
| splat import, 100k splats (round 531) | PLY binary 38.8 ms, SPZ v3 36.2 ms, PLY ASCII 729 ms | 1M under 2 s: 0.27 s PLY, 0.36 s SPZ from a file on disk; 0.40 s / 0.48 s through the editor's import (round 567, timed) |
| splat draw, orbiting, 1280 x 720 (532, 557) | 100k 15.4 ms CPU / 7.8 ms card; 1M 86.8 ms / 6.2 ms (94 ms on the card before round 557) | the card within the frame; the CPU over at 1M (within it since round 566: 38 ms) |
| the card views' first open (557) | 537 ms from an empty pipeline cache, 156 ms from the cache (92.5 s before) | |
| OptiX kernel compile (558) | 19.3 s cold, 6.6 ms warm (RTX 4070 SUPER) | a one-off, cached |
| splat trace, 256 x 256 (533 / 534) | CPU 149 / 107 samples / s at 100k / 1M; card (ray queries) 1,752 / 1,320 | card faster |
| LoopTools, 10k-vertex loops (537) | 1.4 - 9.2 ms an operator | under 100 ms |
| panoramic F12, 2048 x 1024 (538) | 197 - 221 ms; perspective 202 - 207 ms | within 7 % of perspective |
| sky sun on / off (542) | 2.80 / 2.92 ms a frame | within 10 % |
| RT shadows, SideRail (543) | 4.3 - 9.4 ms a frame | within the frame |
| half-float albedo, 4K (551) | 2.29 ms a frame after, 2.37 before | within 5 % |

## Round 557: a million splats, and the card's first open

| Row | Before (round 544's window) | After |
|---|---|---|
| Orbit, 1M splats, card, median / longest frame | 93.7 ms | **6.2 / 6.8 ms** |
| Orbit, 1M splats, CPU, median / longest frame | 108.4 ms | 86.8 / 91.3 ms |
| Orbit, 100k splats, card / CPU, median frame | 16.0 / 15.7 ms | 7.8 / 15.4 ms |
| CPU project, 1M (in the orbit's last frame) | 40.5 ms | 41.0 ms |
| CPU draw, 1M (in the orbit's last frame) | 45.1 ms | 36.9 ms |
| Sort, 1M (a worker's; what the frame waits) | 0.05 ms | 0.05 ms |
| Card first open, empty pipeline cache / written | 92.5 s / 0.16 s | **0.54 s / 0.16 s** |

The timed batch of 2026-11-17 (the hub's, normal priority, a quiet machine; RTX 4070 SUPER, 32 threads), on round 557's
exe. The card meets ADR 0105's 50 ms with room to spare. **The CPU at 1M missed it at this round (86.8 ms; round 566 brought it to 38 ms, see "Round 566"), named:** a
degree-3 splat costs its EWA projection and 48 SH terms every frame, and the 1M array read and written is most of the
41 ms; the compositing's 37 ms is a million alpha-blended ellipses, front to back. The CPU draws the views only when there
is no card (or the card refuses a frame: too close, too big); at 100k the CPU is within budget (15.4 ms). What would move
it further: SH evaluated once per sort (the view direction barely changes while orbiting), and a coarser tile pass for
splats under a pixel.

## Pass 26: skinning on the card (rounds 518-522, task 0501, ADR 0146)

Whole-body poses (the chest, a Puppet handle, a scrub, Play with the springs) were 35 - 70 ms a frame on the stand-in
avatar (292 bones, about 140,000 triangles on 15 skinned meshes) because every moved mesh was posed on the CPU and sent to
the card. Since Pass 26 the card moves the vertices: the editor sends each skin once (rest vertices and weights, up to eight
bones a vertex) and then a palette of 96 bytes a bone (28 KB for 292), and a compute pass before the frame's first pass
writes the posed buffer every pass and view draws. The CPU kernel (round 518) is the reference and what the CPU views
draw; round 519 wrote the pass, 520 moved everything that needs positions off the posed render mesh (picking, snapping,
colliders, exports, Solid, bounds), 521 made outline shells skins and shape keys ranges, 522 timed it and took the Game
view's skins to the card (a Camera Flatten only moves the item's matrix).

`blendity_stress --only posing`, on the card, ms a frame (the hub's timed windows of 2026-11-17, RTX 4070 SUPER; 518 = main
068207d9, 521 = #458, 522 = with the Game view fix). Over-budget rows in the section 42 -> 30 -> 27.

| Row | alone 518 | 521 | 522 | in the world 518 | 521 | 522 |
|---|---|---|---|---|---|---|
| Rotate gizmo on the chest (FK) | 37.3 | 6.9 | **6.9** | 42.6 | 11.2 | **11.1** |
| Move gizmo on the left hand's IK target | 11.6 | 5.2 | **5.1** | 15.9 | 9.3 | **9.4** |
| a Puppet handle (AutoPosing on) | 55.6 | 12.5 | **12.3** | 62.5 | 20.2 | 20.8 |
| G on the left hand's IK target | 15.3 | 5.3 | **5.4** | 19.4 | 12.2 | **13.1** |
| R on the chest | 47.3 | 7.4 | **6.8** | 57.2 | 14.9 | **16.0** |
| a scrub, Scene view only | 47.3 | 8.7 | **7.9** | 60.6 | 18.9 | 20.5 |
| the clip playing, Scene view only | 17.9 | 11.3 | **10.0** | 17.7 | 17.3 | 17.8 |
| Play with the springs | 45.6 | 28.2 | **9.7** | 70.7 | 48.9 | 24.7 |
| a scrub, Scene + Game view | 70.1 | 29.1 | **10.8** | 89.5 | 40.5 | 23.9 |
| the clip playing, Scene + Game view | 20.6 | 18.0 | **11.8** | 35.8 | 19.0 | 18.1 |

Settings rows in the world (the IK-target drag unless named), 518 -> 522: Record on 30.3 -> 16.9; Preview off 28.4 -> 18.8;
the Game view beside 28.3 -> 14.0 (its clip 41.1 -> 12.4); Other Views Follow Drags 45.9 -> 29.2; trails / onion skins /
zoetrope 33.8 -> 23.8 (their scrub 95.6 -> 37.9); Centre of Mass 30.3 -> 20.5 (its clip 13.5); the Avatar window 26.8 ->
20.8; the Rigging window 28.1 -> 18.7; Realtime GI Manual 17.9 -> 14.3; Live Link 31.1 -> 22.3 (its clip 16.2); surface
snapping 27.7 -> 21.4; an F12 Live Preview 30.5 -> 20.0. Not targeted: the path-traced view 811 -> 769, Realtime GI
Automatic 72.5 -> 68.9 (neither slower). `animation` unchanged.

The owner's avatar in the owner's world (`tools/bench_world.py --posing`, #458's build, before the Game view fix): FK chest
39.1 -> 17.1 ms headless, 50.0 -> 16.9 windowed; scrub (Scene view) 38.0 -> 15.4 windowed; the IK rows 10 - 16 ms. The CPU
views (no card): every row as fast or faster than 518's (FK chest 29.9 -> 14.4, scrub 30.4 -> 14.4, Play 28.2 -> 13.8).

**Met and not met.** Every row alone on the card meets 16.7 ms (Q-07). In the world, 27 rows of the section stay over: a
Puppet handle 20.8, scrubs 20.5 / 23.9, the clip 17.8, Play 24.7 and most setting rows (17 - 29). Their frames are the card
drawing the world (the Scene view's render call 6 - 11 ms and lighting 3 - 6 ms; two views draw it twice, the Game view's
render call 15 ms), plus what the setting adds (the extra poses of trails and onion skins, the windows, F12's Live Preview);
skinning, palettes and uploads are under 2 ms in each. Named for the Speed / render stream.

**The gaps ADR 0146's round 520 amendment left.** The vertex deform every frame costs 1.5 - 2.4 ms (skin setup and skinning)
in the drag rows; no row alone is held by it and in the world it is under the world's draw, so it stays. F12 and the path
tracers pose at their snapshot on the main thread, once per pose and object; F12's Live Preview 30.5 -> 20.0 with its frame
in the world's draw, so it stays as amended.

**The outline approximation** (round 521): the shell is the rest's hull skinned, not the posed mesh pushed along its posed
normals - at most 43.7 % of the thickness off on the stand-in with the chest turned 0.5 rad, and 0.37 ms a pose for its four
outlined meshes against 2.37 ms to build today's shell. A blink frame (shape keys as ranges) is 5.5 ms against 3.5 ms posed
(untimed, on the card).

## Round 565: what the card's draw of a world costs

Round 522 left the posing rows in a world held by "the card's draw of the world". Round 565 put a timestamp after each part
of a card frame and a timer on each step of the render call (`gpu::RasterDetail`; the `posing` stress rows print them).
The world's frame is 1 to 2.3 ms of card work at the card's full clock, and 10 to 16 ms once the driver has let the card
fall to its lowest power state (P8, 210 MHz on an RTX 4070 SUPER, at about 30 % load - `nvidia-smi` beside the run): every
part of the frame is 4 to 6 times slower there, the copy out of the same bytes included. One part was the editor's doing:
the world's see-through corners (7 MB) went to the card every frame; each view now keeps them there and sends only a list
that changed (13.1 -> 10.7 ms of card time a frame in P8). What remains over 16.7 ms is the power
state's; see `docs/tasks/0547-card-world-draw-cost.md`.

## Round 566: a million splats on the CPU

| Row (1M degree-3 splats, CPU) | Round 557 | Round 566 |
|---|---|---|
| Orbit, median frame | 84.4 / 84.2 ms | **38.6 / 37.9 ms** |
| Orbit, longest of 40 frames | 94.6 / 91.2 ms | **44.0 / 40.5 ms** |
| Project (in the orbit's last frame) | 38.2 ms | 15.1 / 16.0 ms |
| Draw (in the orbit's last frame) | 36.3 ms | 15.0 / 14.6 ms |
| Project / draw alone (the section's first table) | 36.7 / 29.2 ms | 13.0 - 14.1 / 11.6 - 11.7 ms |
| Orbit, 100k splats, median frame | 14.8 / 15.2 ms | 10.6 / 10.7 ms |
| Orbit on the card, 1M / 100k (not touched) | 5.3 / 3.2 ms | 6.0 / 3.3 ms |

The hub's timed windows of 2026-11-18 (a quiet machine, normal priority, both build slots held; RTX 4070 SUPER,
32 threads; each exe twice, round 557's in the first window, round 566's final exe in the third). Every frame of both runs is under ADR 0105's 50 ms: the CPU meets the budget at a million splats. The round's steps,
each timed against the one before in its own window (the windows differ by a millisecond or two between themselves):

| Step | Orbit, median / longest ms |
|---|---|
| Round 557 | 84.4 / 94.6 |
| The cloud's own order, colours by the span, parallel binning, the tile loop | 49.2 / 54.5 |
| + the sRGB table, no `floor` calls, the budget counted in parallel | 47.4 / 51.4 (project and draw unchanged: 3 ms was the budget's count) |
| + straight into the drawing slot, the list's room reused, 8-byte tile boxes | 38.6 / 44.0 |

What the steps showed: after the first, the frame was limited by the memory it moves, not by arithmetic - the table
instead of three `powf` a splat changed nothing measurable; taking a 64 MB copy, a 64 MB initialisation and a 64 MB
second read out of the frame took 8 ms.

## Round 567: a million splats imported

`blendity_stress --only splats`, the rows "Round 567", in the hub's timed window (2026-11-18, the machine quiet);
the best of three reads of 1,000,000 splats of SH degree 3, the better of two runs:

| file | read ms | unpack ms | setup ms | decode ms | axes ms | validate ms | total ms | peak growth MB |
|---|---|---|---|---|---|---|---|---|
| PLY binary, 236.5 MB, before | 186.3 | 0 | (in decode) | 253.9 | 118.9 | 29.7 | 588.8 | 435.0 |
| PLY binary, 236.5 MB | 184.1 | 0 | 27.1 | 19.1 | 11.4 | 31.8 | 273.4 | 435.0 |
| SPZ v3 gzip, 45.1 MB, before | 32.0 | 253.7 | (in decode) | 76.4 | 123.0 | 29.2 | 514.3 | 356.2 |
| SPZ v3 gzip, 45.1 MB | 32.3 | 252.7 | 24.7 | 13.4 | 11.5 | 30.2 | 364.9 | 356.2 |

The cloud itself is 225.1 MB. Through the editor's import (the file copied into the project, read on a worker) the
PLY lands in 0.40 s and the SPZ in 0.48 s; the longest frame while the worker reads was 9.9 ms and the landing frame
1.3 ms. What is left is outside the readers: the file read for a PLY, the inflate for an SPZ.

## Pass 28: the follow-ups of Passes 26 and 27 (rounds 562-573)

Every row is from its round's own entry and section (the hub's locked timed windows of 2026-11-18, the machine quiet;
RTX 4070 SUPER, 32 threads); nothing was measured again for this table.

| Row | Before | After | Budget |
|---|---|---|---|
| A million splats drawn on the CPU, orbiting, median / longest frame, two runs (round 566) | 84.4 / 94.6 and 84.2 / 91.2 ms | 38.6 / 44.0 and 37.9 / 40.5 ms | 50 ms a frame (ADR 0105): met, every frame |
| 100,000 splats on the CPU, orbiting, median, two runs (566) | 14.8 / 15.2 ms | 10.6 / 10.7 ms | 50 ms: met |
| A million splats read from disk, PLY / SPZ (567) | 588.8 / 514.3 ms | 273.4 / 364.9 ms | under 2 s: met |
| The same through the editor's import, to landing (567) | 1.19 / 0.70 s | 0.40 / 0.48 s; the longest frame 9.9 ms | 50 ms a frame while a job runs: met |
| The SideRail world on the card, a Puppet handle dragged (565) | 21.1 ms | 19.0 ms | 16.7 ms: not met |
| The same, Play (565) | 23.7 ms | 24.6 ms | 16.7 ms: not met |
| The same, scrubbing with two views / with one (565) | 24.3 / 19.1 ms | 22.6 / 18.3 ms | 16.7 ms: not met |
| The same, a clip playing (565) | 17.6 ms | 17.3 ms | 16.7 ms: not met |
| The card's own time for the world's frame in its P8 power state (565) | 13.1 ms | 10.7 ms (about 1 ms at full clock) | - |
| The CPU views' depth on triangles a third of a pixel across, at 8 m (572) | 70 mm off along the ray | right to its last bits | - |
| Orbiting the Scene view on the CPU / moving an object, two runs, with 572's depth (572) | 7.24, 7.08 / 15.85, 14.52 ms | 7.05, 7.01 / 14.44, 14.82 ms | no slower: met |
| Sculpt dabs on the 500k-face sphere, a frame; Draw's median frame on the CPU views / on the card, two runs (562) | 1.5 ms; 17.0, 17.2 / 6.9, 7.0 ms | 2.2 ms; 17.9, 18.2 / 7.5, 7.5 ms (the brush's point from the mesh's own faces) | - |

The world rows of round 565 moved less than the 3 ms one build moves between two runs, so they are unchanged, not
improved. What holds them is not the editor's work: the world's frame is 1 to 2.3 ms for the card at its full clock
and 10 to 16 ms once the driver has let it fall to P8 (210 MHz), where every part of the frame is 4 to 6 times slower.
The editor changes no driver or power setting; what could be done is the owner's to decide (round 565's entry).

## Round 589 — Cold Edit Mode entry

On the Ryzen 9 5900XT and RTX 4070 SUPER, the 501,760-face sphere sends 108,257,280 bytes when it first switches from smooth object shading to its flat Edit Mode cage. A serial/parallel probe on the integrated `22ead0eb` build measured 25.113/17.708 ms median for packing its render vertices. The 50k control took 15.8 ms on both paths. These are instrumented app observations.

In three alternating cold full-selector pairs on the matched Release builds, entry took 141.5/107.2, 101.4/96.4 and 100.6/99.6 ms (baseline/candidate). The 1.8 ms median gain fell within the variation of each build and the parallel packing change was rejected. The dedicated GPU and CPU first-frame captures preserved the mesh and cage pixels. Task 0571 records the controls, upload, memory and frame diagnostics.

## Round 594: Textures window first open

The full `asset_windows` section creates the textures with `newtex` before it opens the window. The Textures window now resolves ordinary files' directories once per scan and uses the existing path conversion for special entries. The 2,000-texture first-open survey baseline was 244.7, 255.5 and 268.9 ms against a 100 ms budget. Three quiet before/after pairs measured 281.0 → 77.7, 291.7 → 79.7 and 294.7 → 91.2 ms. The next frame took 2.3–2.9 ms after the change, and the 2,000-texture scroll and filter p95 stayed within 3.1 ms. All Materials, History and command palette controls stayed within budget. Task 0576 records every scale and repeat.

## Round 595: moving one cube among 50,000

In the 60-frame Shaded `scene_views` drag, checking which Vulkan instance rows had changed reduced rows written from 150,000 to one per frame. Mean card-write time fell from 8.40 to 0.66 ms, while collection still averaged 87.86 ms. The median frame moved from 221.7 to 214.5 ms (3.25%), below the 5% adoption threshold. The 10,000-cube drag medians were 41.4 and 40.4 ms. The 50,000-cube orbit medians were 14.0 and 12.3 ms with zero rows written in both builds. The candidate was withdrawn. [Task 0577](tasks/0577-moving-object.md) records the matched conditions and tails.

## Raspberry Pi 5 editing assessment (round 596)

See [the Pi 5 assessment](perf/0578-pi5-baseline.md) and [the physical-board acceptance procedure](perf/0578-pi5-acceptance.md) for the 720p editing workload, frame and memory budgets, and Vulkan requirements.

## Round 610: filtered camera lighting in Play

A Vulkan filtered camera can evaluate opaque lighting once for both display colour and linear light. In three within-process trials of the baked `avatarworld` Play scene, this reduced median editor frame time by 5.1–8.2%. Each trial interleaved 160 frames per path. Median frames on the RTX 4070 SUPER changed from 24.82 to 22.78 ms and from 24.59 to 22.69 ms on repeat. On the RTX 3060 Ti they changed from 16.20 to 15.38 ms. The 95th-percentile frame time also improved on both cards. Four separate whole-program runs recorded substantial GPU power-state variation and gave no consistent speedup. See the individual runs, controls and image-parity results in [task 0592](tasks/0592-filtered-camera-lighting.md).

## CPU scheduling under inherited Linux affinity (round 613)

On a 32-CPU x86-64 host the built-in scheduler test process peaked at 32 threads when restricted to either one CPU or a noncontiguous pair. With affinity-aware sizing the corresponding peaks were one and two. Both builds peaked at 32 when unrestricted. Each observation repeated three times. A native four-vCPU ARM64 build also respected one-, two- and four-CPU masks, rendered a 720p CPU image and passed 4,102 editor/input checks. [Task and test evidence](tasks/0595-cpu-affinity.md)

## Round 614: reuse uploaded transparent corners

When a Vulkan view reuses its sorted transparent corners, it can keep the device buffer by comparing generations. In four matched RTX 4070 SUPER posing runs, eligible rows reduced corner writer time from 0.31–0.63 ms per card frame to under 0.005–0.08 ms. End-to-end results varied across rows. The interleaved follow-up stayed within the predeclared median and p95 margins. A fixed-clock replay matched the Rigging clip's full workload and both clips' raster work in every pair. Asynchronous Live Link mesh and deform sends varied, limiting that row's whole-frame comparison. [Task 0596](tasks/0596-transparent-corner-reuse.md) records the timings, shader and power-state checks, and workload counts.

## Round 615: gzip SPZ inflate memory

Median of five paired fresh-process samples on x86-64 WSL 2 with four job threads and GCC 15.2. The synthetic
SPZ v3 file contains 1,000,000 splats at SH degree 3 and expands from 60,773,370 to 65,000,016 bytes.

| Stage | Peak RSS before | Peak RSS after | Time before | Time after |
| --- | ---: | ---: | ---: | ---: |
| Gzip inflate, compressed input preloaded | 187.06 MiB | 125.14 MiB | 266.02 ms | 205.04 ms |
| Complete SPZ file import | 350.43 MiB | 350.40 MiB | 469.68 ms | 430.81 ms |

The full import still holds the decompressed data while building the cloud. Full-import times overlapped
across runs. The task spec records the ranges and measurement method.

## Round 617. Existing Textures library in a fresh process

At 1600 × 900 with CPU viewport rendering, the median first open of an existing 2,000-texture library fell from 334.5 to 169.0 ms at default parallelism and from 351.0 to 244.7 ms with a parallelism ceiling of two. Three matched fresh processes per build at each limit used the same nested fixture. The OS file cache was uncontrolled and potentially warm. Following frames and same-process reopens took 3.5–3.9 ms. First open still exceeded the 100 ms budget. Independent checks verified the visible names and count, case-insensitive search, stable selection, and thumbnail pixels. [Task 0599](tasks/0599-cold-textures.md)

## Round 619: Legacy SPZ full-import memory

Five paired fresh processes per CPU count on dependency-free x86-64 WSL 2 with GCC 15.2 at `-O2`.
Both revisions imported the same 60.77 MB synthetic SPZ v3 file with one million SH degree 3 splats.

| Permitted CPUs | Baseline peak RSS | Candidate peak RSS | Baseline elapsed | Candidate elapsed |
| --- | ---: | ---: | ---: | ---: |
| 4 | 350.46 MiB | 292.56 MiB | 473.42 ms | 417.94 ms |
| 2 | 350.38 MiB | 292.51 MiB | 468.15 ms | 461.83 ms |

Values are medians. The candidate releases the compressed input before allocating decoded attributes.
All six output arrays had matching element counts and digests in every run. The task spec records the
paired differences and elapsed ranges.

## Round 620: Baked-corner arena growth

On an RTX 4070 SUPER with an emulated integrated profile, a 48-triangle scene reserved 1 MiB at first growth, down from 64 MiB. The 640,012-triangle scene used one growth allocation and copied 1,152 bytes in each version. Its upload-frame p95 was 5.84 ms before and 6.14 ms after. Progressive growth to 60,012 triangles used four allocations and copied 6,724,608 bytes. Its upload-frame p95 was 17.17 ms, up from 4.82 ms. All 24 before-and-after pairs matched display, depth and IDs. The native discrete policy kept its growth sizes.

## Round 621: Single-segment bevel of a 50k-face sphere

Applying the Bevel modifier to every edge of the sphere took 439.6 ms median on the Windows release build, down from 574.0 ms. With one logical CPU the median fell from 537.9 to 452.3 ms. Peak working set fell by roughly 18 MiB in each configuration. The candidate was faster in all 16 paired measurements. The topology and mesh attributes matched the reference, including after adjusting the operation with F9 and using Undo. [Task 0603](tasks/0603-single-segment-bevel.md)

## Round 622: Moving one object in a 50k-object scene

On the Windows RTX 4070 SUPER, matched shaded drags fell from 244.10 to 220.75 ms median and from 285.48 to 245.18 ms p95. The collector reserved 22,120,920 bytes for the draw list immediately after a warm miss, down from 44,241,840 bytes. The 50k two-view control changed from 108.29 to 108.39 ms p95. At 10k objects, the pooled drag p95 fell slightly while both individual launch orders showed a small increase. [Task 0604](tasks/0604-moving-scene-collection.md)

## Round 623: Windows Textures directory discovery

The median first usable frame with a complete 2,000-texture library took 123.2 ms at default parallelism (177.6 ms before) and 193.4 ms with two workers (242.6 ms before). The round removes 2,000 extra Windows attribute queries during discovery. Both settings remain above the 100 ms target. The median next frame took 3.7 and 3.8 ms respectively. The fresh-process CPU viewport runs used an uncontrolled OS file cache. [Task 0605](tasks/0605-cold-texture-directory.md)

## Round 629: First CPU splat acceleration build

Five fresh process pairs per shape and backend prepared one million splats on x86-64 WSL using GCC 15.2 and two distinct cores of a Ryzen 9 5900XT. Peak figures are median process RSS through the first build, including the input cloud.

| Visible splats | CPU backend | Baseline peak | Candidate peak |
| ---: | --- | ---: | ---: |
| 1,000,000 | Built-in | 363.90 MiB | 321.31 MiB |
| 984,375 | Built-in | 362.22 MiB | 340.29 MiB |
| 1,000,000 | Embree | 413.96 MiB | 413.93 MiB |
| 984,375 | Embree | 410.85 MiB | 410.82 MiB |

The largest reduction came from applying the built-in hierarchy's leaf permutation without a second full array. With only 15,625 visible splats, process peak changed negligibly on either backend. The benchmark exercised CPU builds and ray queries; physical Raspberry Pi measurements remain open.

## Round 630: Textures preview latency on two cores

In five matched Windows runs on two distinct cores, first scroll into unseen textures improved from 56.6 to 53.0 ms and warm reopen from 3.6 to 1.7 ms for a 2,000-asset library. A cold open's median fell from 193.5 to 189.0 ms, with two slower pairs. At desktop concurrency, cold open improved from 119.7 to 89.2 ms and first scroll from 41.3 to 9.8 ms. The measured working set after first scroll increased 0.1 MB on two cores and 4.6 MB at desktop concurrency. Panel pixels and full-size export PNGs matched the integration baseline. [Task 0612](tasks/0612-texture-preview.md)

## Round 631: CPU shadow memory after lowering the quality tier

In a generated sun-lit scene at 1280 × 720, the baseline retained 20 MiB of CPU shadow depth after switching from High to Low. The candidate retained 4 MiB at the same checkpoint in single and split views. The first caster edit used 12 MiB versus 28 MiB. A Low launch kept the same cache build counts. Returning immediately to High rebuilt one completed map. Across six paired runs on two physical desktop cores, settled process working set fell 15.57–16.35 MiB. The immediate return to High took 3.68–7.99 ms longer. The 16-edit median changed by at most 0.19 ms, and lifetime peak memory showed no consistent change. The active depths and both view images matched. See [task 0613](tasks/0613-low-tier-shadow-cache.md) for the measurements and controls.

## Round 632: Recalculate Normals

On the Ryzen 9 5900XT with one logical processor on each of two physical cores and two workers, Recalculate Normals on the 2.10M-face solidified mesh took 436.1 ms before and 290.2 ms after (medians). The three pairs saved 132.3, 145.9 and 153.3 ms against 2.5 ms between identical baseline runs. At full affinity with 32 workers the arm medians were 450.7 and 309.9 ms. All three pairs also improved on the 33.5k and 527.4k controls at both affinities. The largest row remains above the 100 ms modeling target. The stress timer covers the mesh operation invoked by Edit Mode. [Fixtures, controls and complete measurements](tasks/0614-recalculate-normals.md)

## Round 633: Importing binary point-cloud PLY files from disk

On a generated 236.5 MiB, million-point degree-3 PLY, bounded disk reads reduced the dependency-free Windows import peak from 470.6 to 242.0 MiB on two physical cores and from 470.7 to 242.1 MiB on four. Through the headless editor import and a subsequent frame, peak working set fell from 491.8 to 322.9 MiB and from 492.0 to 322.6 MiB, respectively. Median editor elapsed times changed from 751 to 708 ms and from 621 to 572 ms. Task 0615 records the five-pair ranges, the wide-record case, small-file timings and the warm file-cache method.

## Round 636: CPU live procedural close-ups

The live evaluator prepares the layer order for stacks without a remapper once per snapshot, including the shorter order for height samples. For the 1080p Bricks close-up, the median paired live-frame saving was 6.73% on two physical cores and 8.03% at normal Windows affinity. Median live/image ratios fell to 2.63× and 2.58×. Both remain over the 2× target. Task 0618 records the exact frame, memory and baseline-only controls.

## Pass 35: representative editor and stress measurements

At `68dafe59`, CPU orbit averaged 7.12 ms with the desktop defaults and 27.79 ms with a two-thread job-system cap. Moving an object averaged 15.57 and 58.38 ms. Unpacking a generated 100-object Unity package synchronously and drawing the following headless frame took 494.1 ms. The complete [Pass 35 survey](perf/0620-pass35-survey.md) gives fixture sizes, CPU and card paths, first-use costs and exclusions.

## Low-end Linux VM profiles (round 640)

The [four-profile report](perf/0622-low-end-vm.md) records native Linux CPU editor measurements under enforced CPU and RAM budgets and the limits of the device comparisons.

## Round 642: mesh and object editing
The [complex editing benchmark](perf/0624-mesh-editing.md) separates command latency from the
follow-up frame and verifies the operation's geometry, selection and undo.

## Round 643: Sculpt pointer workloads

See [the Sculpt action inventory and checked pointer benchmark](perf/0625-sculpt.md) for the normal and single-CPU runs.

## Round 645: export and assign a separate texture set

On a 2048² four-layer surface, eliminating the duplicate set write saved 2.14 s with 32 workers and 2.54 s with two. A separate comparison measured an additional 195 / 178 ms saving on plain export from recognizing repeated PNG rows. All seven files matched between each pair. See [the workloads, controls and inventory](perf/0627-complex-texturing.md).

## Round 646: Articulated animation and rigging

The [animation and rigging workload report](perf/0628-animation.md) records control, humanoid and quadruped measurements, deformation checks and coverage limits.

## Round 647: Complex viewport, path tracing, splats and camera output

See the [round 647 measurements](perf/0629-rendering.md) for the workloads, controls, backend participation and output checks.

## Round 648: whole-program complex tool survey

The [Pass 36 survey](perf/0630-survey.md) and its [per-action register](perf/0630-inventory.tsv) link source names to workload checks, measurements and open gaps.

## Round 649: Reference Board image duplication

An 800×600 CPU viewport displayed a grid of 8×8 placements referencing one image. Five alternating baseline/candidate pairs per size measured the first frame after duplicating the selected items. The board now skips per-placement file canonicalization when its full-resolution export override table is empty.

| Placements before → after | Previous median frame | New median frame |
|---|---:|---:|
| 2 → 4 | 0.6 ms | 0.3 ms |
| 512 → 1,024 | 66.7 ms | 5.4 ms |

## Round 650: single-control Noise Reduction

On a 4096² image, skipping an inactive channel reduced Linux cold apply time for Luminance and Color. The Windows release candidate changed raw floating-point output, including with both controls enabled. The existing kernel remains in place. See [gesture, cache and output comparisons](perf/0632-single-control-noise.md).

## Round 651: dense UV Reset redraw

The [UV redraw measurements](perf/0633-uv-redraw.md) compare command-to-frame time and pane pixels across nine layouts, including a 4K offscreen control.

## Round 652: dense Sculpt viewport shading

On a 500k-face rough sphere and two logical CPUs, deferred shading fell from 25.02 to 21.18 ms during standard Draw. Complete move frames improved by 5.95% for standard and 4.64% for broad Draw across five alternating pairs. Normal-affinity gains were smaller. [Gesture, control and parity measurements](perf/0634-dense-sculpt.md).

## Round 653: 4K image quarter turns

A 16 × 16 tiled copy saved a median paired 27.34 ms at two workers and 4.95 ms at 32 workers when applying a 4096-square quarter turn to a preallocated destination on Linux. The allocation-inclusive saving was 77.28 ms at two workers and inconclusive at 32. The Windows release output matched the original in every raw pixel comparison. [Round 653 results](perf/0635-image-adjustments.md)

Round 657 measures Scene and Game drag frames, configured AgX, MoonRay process memory and finished editor bakes. [Measurements and reproduction](perf/0639-rendering.md)

## Round 658: Tool input coverage

[Input results and outstanding controls](perf/0640-input-sweep.md) records the real gestures, their controls and the older backlog dispositions. The [per-action register](perf/0630-inventory.tsv) links each supported conclusion to its evidence.

## Constrained splat and Unity imports (round 659)

The [import profile report](perf/0641-constrained-imports.md) records stage timings and memory peaks for a streamed PLY and a Unity scene under native Linux VM limits.

## Round 662: Cold Textures startup in a mixed project

An early filename filter saved a median 0.3 ms at default concurrency and 1.7 ms with two workers in a fresh Windows process on a project with 144 textures and 6,912 additional unrelated files. The experiment fell below its thresholds and was removed. [Round 662 results](perf/0644-textures-startup.md)

## Splat axis-conversion experiment (round 664)

On the two-CPU WSL ext4 profile, specializing three spherical-harmonic band loops moved median axis conversion from 122.71 to 123.29 ms and total PLY import from 285.28 to 288.75 ms. The [experiment record](tasks/0646-splat-axes.md) documents byte parity, matched pairs and the rejection.

## Round 669: Complex texture preview, paint and bake

A four-layer 2048-square texture on the frozen Windows CPU path took 442.0 ms to settle its painted preview at default concurrency and 1,865.0 ms at two workers. The texture bake took 1,680.5 and 7,207.9 ms, respectively. Each figure is a median of three fresh processes. [Inputs, timing boundaries and checks](perf/0651-texture-paint-controls.md)

Task 0652 records [visible Lighting and World field checks](perf/0652-lighting-inspector.md), including the generated HDRI picker failure and its working disk control.

## Round 674: Pass 38 coverage consolidation

The [inventory reconciliation](tasks/0656-inventory-consolidation.md) records the signed inputs, counts and reproduction command for the [tool register](perf/0630-inventory.tsv).

## Round 657: blend-shape lookup during posing

Shinano inside SideRail ran 57 spring chains during every movement of the matched IK and FK drags. The indexed scratch build saved about 1.6–2.0 ms of mean editor work per movement. Some editor intervals still exceeded 16.67 ms. See [task 0657](tasks/0657-ik-fk-frame-budget.md) for the fixture, two alternating comparisons per gesture and their limits.

## Round 658: Play frame order during a rig drag

The ordinary editor loop presented 600 sampled movement frames with physics active. Cadence exceeded 16.67 ms in 5 of 120 intervals for Shinano alone and 120 of 480 in SideRail. See [task 0658](tasks/0658-play-pose-order.md) for the fixture and native same-frame check.

## Round 659: Vulkan presentation during a physics-enabled pose

Queued Vulkan presentation reduced SideRail's mean editor work from 18.47 to 11.42 ms for IK and from 16.92 to 11.65 ms for FK. The worst intervals were 22.31 and 22.90 ms. Each movement stepped springs once and processed 57 chains. See [task 0659](tasks/0659-vulkan-queued-presentation.md) for the alternating comparison and all four fixture and gesture results.

## Round 660: staggered skin-key verification during posing

SideRail FK's worst movement interval fell from 19.79 to 14.34 ms, with all 120 timed moves within budget. SideRail IK's worst fell from 23.67 to 16.82 ms, with one miss out of 120. See [task 0660](tasks/0660-stagger-skin-key-verification.md) for standalone Shinano measurements, first-move timings, and cache correctness checks.

## Round 661 — sparse skin-weight verification

The skin-key membership scan uses a block screen on sparse vertex groups. Cache verification still visits the same groups on the same schedule. Across four 120-movement IK and FK cases on Shinano and SideRail, per-case skin-key p95 fell from 2.25–2.42 ms to 1.07–1.21 ms. The control missed two 16.67 ms deadlines and the optimized scan met all 480. Longer expiry cases are tracked separately.

## Round 662 — refresh kept Vulkan rows in cohorts

Refresh stable opaque rows across held movements. Transparent rows still refresh together to avoid frequent re-sorting and repacking. In 120-movement SideRail runs the peak row count fell from 360 to 75 in IK and 77 in FK. With the optimized weight scan, peak host GPU work fell from 4.38 to 4.08 ms in IK and from 4.32 to 3.95 ms in FK. The joined short replay met all 480 deadlines.

## Round 664 — retire aged Vulkan mesh allocations off the editor thread

An age sweep invalidates its card mesh IDs together. The worker spaces physical mesh-batch frees across frames, so the driver can make progress on graphics work between them. Count and byte limits cover pending and actively freeing allocations. Memory pressure drains the queue without the pacing pause. The production replay met all eight retirement intervals and all release and following-frame deadlines. Two of the 4,800 movements exceeded 16.67 ms before retirement began. Q-07 remains open.

## Round 665 — avoid repeat transparency packing and a fresh scene fence

Fresh transparency jobs prove whether the previous corner packing can serve the refreshed rows. On SideRail, scheduled refreshes previously sorted 24,419 triangles and packed 73,257 corners even when Vulkan kept the existing GPU upload. The scheduled transparency stage fell from a median 1.87–1.91 ms to 0.41–0.46 ms on the measured SideRail runs. Due ordinary meshes below the memory budget retire before an eligible asynchronous Scene submission. All SideRail expiry and following intervals met 16.67 ms in the joined runs. Q-07 remains open for the remaining intervals.

## Round 666 — reuse CPU transparency bounds across row bands

The CPU transparent pass keeps the stable blend order when visiting bands. It builds only bounded band references and retains a sorted scan for heavy overlap. At 1280 × 720 on the constrained two-core CPU viewport, the 16,384-triangle blended fixture's frame p95 fell from 14.93–16.92 ms to 11.17–13.58 ms. Dense headless work remains above the 6.94 ms target for 144 FPS.

## Round 669: automatic overlap checks on two cores

On the pinned WSL fixture with 5,000 selected faces, 8 GiB and zero swap, repeat-redraw p95 fell from 62.88 to 30.93 ms across both executable orders. The candidate deferred fresh automatic work until a quiet interval and eliminated previous-worker overlap with the measured repeat. The isolated idle control showed the added feedback cost. See [task 0669](tasks/0669-overlap-edit-tail.md) for the matched redraw, readiness, and completion measurements.

## Round 672: stationary CPU viewport shadow reuse

In the generated dense playback fixture on two pinned WSL cores, 8 GiB and zero swap, the stable shadow frame eliminated 30 stationary redraws per trial. The map still drew the moving caster at each pose. The separate crossing probe measured a mean 19.37 ms reduction within a bucket, a mean 2.81 ms reduction at center-only changes, and a mean 2.73 ms increase at combined center and radius changes. Dense frames still exceeded the 6.944 ms work budget. See [task 0672](tasks/0672-stable-cpu-shadow-frame.md) for the timing, coverage, and isolated controls.

## Round 673: Unity GUID-index reuse

In the constrained native WSL import fixture, unchanged index medians fell from 1.50 to 1.30 ms at 100 objects, 10.95 to 8.10 ms at 1,000 and 22.55 to 15.65 ms at 10,000. The saved results matched exactly. First-index overhead and first whole-import costs varied by size. See [task 0673](tasks/0673-reuse-unity-metadata-hashes.md) for the paired results and validation boundaries.

## Round 677: warmed overlap markers on two cores

On the 1,000-face fixture, the warmed framed Scene p95 fell from 8.39–11.29 ms to 1.10–1.19 ms with two pinned cores, an 8 GiB ceiling and no swap. The editor compares the actual underlay before replaying the pixel patch, and keeps the normal draw as the fallback. See [task 0677](tasks/0677-overlap-marker-reuse.md) for the small and offscreen controls, cache lifetime and exact output comparison.

## Round 681: stable loaded material catalogs

In the paired 10,000-material test, the median steady frame fell from 0.82–0.88 ms to 0.44 ms after removing the repeated catalog signature. The single-entry control changed by 0.003–0.006 ms. Rebuilding after an actual addition cost more in both instrumented orders. The exact saved scenes and ordered keys matched at all three sizes. [Task 0681](tasks/0681-material-catalog-frame-hashing.md)

## Round 682: Dense flat-mesh Edit Mode entry

On the two-core, 8 GiB, zero-swap CPU fixture, the 500k-face sphere's command and first frame took 334.53–337.00 ms on stock and 244.95–247.66 ms with direct corner-normal writes. Its first flat mesh build fell from 124.42–130.41 ms to 70.89–71.78 ms. The 50k control's 5.52 ms gain and 3.39 ms slowdown fell within the two stock runs' 11.38 ms spread. See [task 0682](tasks/0682-cold-edit-mode-entry.md) for the paired clocks and exact display, geometry and overlap evidence.

## Round 684: CPU Bloom on fresh Game frames

The Low-tier World fixture at 524 × 257 fell from 77.66–77.69 ms to 70.54–70.84 ms median Game work. At 782 × 383, World fell from 121.72–123.37 ms to 114.80–115.17 ms and the small scene fell from 51.43–52.15 ms to 45.81–45.95 ms. These are forced Game redraws on two cores. The held Game medians changed by at most 0.012 ms. See [task 0684](tasks/0684-cpu-game-frame-attribution.md) for the paired controls and exact pixel, depth, ID and HDR evidence.

## Round 697 CPU realtime lightmap gather

Matched two-core Linux trials saved 2.25–4.68 ms per 16,384-texel batch including coefficient preparation. Dense full-slice headless Editor frame medians improved by 5.147 and 1.417 ms across the two orders, beyond 0.741 ms of stock drift. Every full slice still exceeded 6.944 ms. [Measurements and controls](perf/0697-realtime-lightmap-ray-coefficients.md)

## Round 711 LightTree split prefix

With two CPU cores, 8 GiB and zero swap, Rendered Camera Preview's seven steady rig-drag frame bodies were 5.2–6.7% faster on the 14,988-emitter fixture. LightTree rebuild time fell by 137–154 ms in total across the seven moves. All seven frames still missed a 144 FPS deadline. Fixed-sample visual output matched exactly.

## Round 713 Toon Point falloff

On the two-core, 8 GiB CPU Scene rig drag, median paired frame-body savings were 15.89 ms forward and 14.03 ms reverse across seven steady move samples. The candidate medians were about 148 ms per move. All seven moves in each order still exceeded the 144 FPS frame budget. Output matched exactly, including the transparent Toon cases.

## Round 715 CPU Bloom tent coordinates

In mirrored two-core, 8 GiB CPU runs, median redraw frame-body times fell by 8.24 and 7.93 ms in Game-only and 11.08 and 11.97 ms in split Scene and Game, beyond matched stock drift in both orders. Candidate medians were about 68 ms and 88–89 ms, respectively. Filters-off frame-body changes stayed within stock drift. The default split held frame was 0.104 ms slower in reverse against 0.093 ms of stock drift.

## Auto Colliders reference protocol (0934)

Compare matched cold and warm previews, manual edits and 90-step Jolt replays on the same machine in a Hub window. The driver excludes five warmups and retains 30 iterations for median and nearest-rank p95. Report process peak working set and part count with each series. Reduced builds leave Jolt unavailable. The protocol supplies no measured release claim.

## Round 1250 — Live Link load and visible latency

The [capture guide](../tools/artist126/perf/README.md) covers the workload matrix, evidence fields, and per-destination timing and final accuracy checks.
