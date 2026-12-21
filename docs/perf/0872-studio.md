# Studio 1.2.1 stress survey

**Decision** — Hold release signoff. The 67 registered sections ran in full mode on each of two configurations. All 134 native section processes exited successfully. The two report audits returned exit code 2 and require review. Several budgets remain unmet and the reduced Linux build cannot exercise all rendering paths. A successful exit alone does not establish that a workload ran on a particular device.

The [supplemental checks](0872-supplement.md) cover Godot interchange, continuous stair support, emission, reflection costs and animation.

## Scope and reproducibility

- The [0872 plan](../tasks/0872-final-stress.md) uses the native source at 4489141228231dbc79660637ffa2da86478340f6 on a Ryzen 9 5900XT. Windows used MSVC 14.51, the full libraries, RTC and an RTX 4070 SUPER. Ubuntu under WSL used GCC and no optional libraries. Timings should only be compared within a configuration.
- Run `python tools/studio_stress.py ROOT prepare EXE --review REVIEW --threads 4` in the matching clean tree. Use a fresh external ROOT per system. Run `python tools/studio_stress.py ROOT run SECTION` once for each name from `python tools/studio_stress.py ROOT list`, then `python tools/studio_stress.py ROOT audit stress/results/baseline.md`. Each section has a separate project, trash, cache, preferences and output folder.
- The first six were editor_ui, editor_render, editor_fuzz, modifiers_ngon, pushpull and curved, then all remaining sections in registration order. Substring selection can execute additional workloads. In particular, textures repeats procedural_textures. Count a repeated result once. The coordinator recorded six quiet samples before starting and zero build/test interference flags. The surveys ran sequentially.
- The Windows executable SHA-256 was `1b9401f6de336b784858af88a62f842e399e61028454d05fe5467bda178454da`. The Linux executable SHA-256 was `c960e539f1a8e22cd7957aaa39d47d17103451672beb5b3e8efbd4ec8e72eb73`. The original logs, Markdown, CSV, plans and per-section receipts remain in the Hub scratch directories `C:/blab/studio-stress-4489` and `~/studio-stress-4489` in Ubuntu.
- Windows recorded process working sets by sampling every 250 ms. LoopTools finished without a sample. Linux used the maximum resident set reported by GNU time for the runner and its children. The largest observed demand was the bake at 14,880,620,544 bytes on Windows and 14,522,124 KiB on Linux. These are host memory figures. The Windows device log sampled both cards separately.

## Findings in priority order

1. **Geometry and recovery.** The editor fuzz runs each delivered 10,621 events over 6,000 frames. Both reported zero crashes, stale pictures and missed changes. The geometry issues below remain real findings even when the totals agree with earlier runs.
2. **Long interactive waits.** Entering Edit Mode on the 500k sphere took 156.4 ms on Windows and 293.9 ms on Linux. Five Windows responsiveness rows exceeded budget and one Linux row did. On first use the Windows Render window took 206.0 ms and Spin / Lathe took 117.9 ms. Windows Grid and Array took 110.6 ms and 104.5 ms. On Linux, Spin / Lathe took 114.4 ms and Array 112.1 ms. The separate operations sweep ran 1,062 actions and omitted 32 verbs by design. One Windows action exceeded 50 ms (GPU list at 206.9 ms). Linux had 49 above 50 ms and none above 100 ms. Inspect the [editor](../../src/editor/editor.cpp) work on the main thread before changing the overlap checks.
3. **Repeated shading and deformation.** The table below separates measured values from matched comparisons. A slower absolute time on another build or a different number of threads cannot identify a regression.
4. **Offline reference work.** The bent-tunnel lighting reference took 191.16 s on Windows and 170.65 s on Linux. The 72-light hall reference took 176.55 s and 154.77 s. These high-sample reference bakes dominate individual timed rows. Keep them separate from interactive frame times and production-quality bakes.

### Geometry

| Workload | Windows | Linux |
| --- | --- | --- |
| Push/Pull | 26,620 operations, 0 problems, 394 overlaps | 26,608 operations, 0 problems, 394 overlaps |
| Modifier tools | 11,540 operations and 510 shapes, 0 problems | 11,540 operations and 450 shapes, 0 problems |
| Curved mesh | 5,032 operations, 6 problems, 67 overlaps | 5,036 operations, 3 problems, 68 overlaps |

The Push/Pull and curved problem and overlap counts are consistent with prior platform-specific results in the [changelog](../../CHANGELOG.md). Exact-path L-stair seed 442 reported overlapping flat faces on Windows. Running that seed independently on db082145 and 44891412 produced the same 131 faces, one unresolved case and two overlapping pairs. Reproduce with `BLENDITY_BLOCKOUT_PRESET_SWEEP=1`, `BLENDITY_BLOCKOUT_PRESET=6`, `BLENDITY_BLOCKOUT_PRESET_SEED=442`, `BLENDITY_BLOCKOUT_DEBUG=1` and `--only blockout` using the full libraries. The [preset sweep](../../stress/stress_blockout.inc) checks exact and grid geometry separately.

### Repeated work

| Metric | Windows | Linux | Target or comparator |
| --- | ---: | ---: | --- |
| Toon / PBR | 1.24× | 1.00× | 1.15× plus 0.05 ms |
| Line Art / Edge Outline | 2.96× | 2.11× | 2.5× with 10% tolerance |
| Axis / plain material | 1.62× | 1.74× | under 1.6× |
| Live Bricks / image | 2.53× | 2.16× | under 2× |
| 1,024 square texture, eight layers | 237.16 ms | 185.59 ms | 150 ms at eight threads |
| Initial Mesh Deform weights | 510.84 ms | 803.33 ms | 200 ms at eight threads |
| Warm Mesh Deform | 2.50 ms | 2.86 ms | 5 ms |

The [native runner](../../stress/stress_main.cpp) records budget failures as problems in the Toon and Line Art rows. Those flags refer to timing. The [shading](../../src/render/shading.cpp) and [raster](../../src/render/raster.cpp) paths differ for uniform PBR and Toon. The Windows Scene views report also contains 20 over-budget rows, including configurations with reuse disabled. Several rows measure related frame workloads, so these are not 20 independent regressions. Compare the two absolute costs as well as the ratio. The texture case exercises [procedural evaluation](../../src/texture/procedural_texture.cpp). The bind row uses 20,002 vertices and 1,280 cage triangles, compared with the original target of about 1,000 triangles. It includes the first [weight computation](../../src/scene/mesh_deform.cpp), while the warm row reuses the weights.

The Linux configuration reported no Vulkan GPU. Its GPU, viewport, GI, raster, OptiX and Scene views results give no hardware coverage. CPU splat timings cannot serve as GPU evidence. See [the separate Windows reflection check](../tasks/0874-reflections.md) for the verified device transitions.

## Receipt audit and supplemental measurements

The original reader rejected three reports on each platform. The revised reader reconciles indented Markdown cells against their CSV values and checks interleaved progress messages against the emitted notes. It validates 67 reports on each system, with none incomplete. The Linux curved log specifically split a projected-draw note in the middle of a word. The raw records were retained. Both audits still return 2 because of flagged observations and missing comparable baseline rows. Windows has 606 rows with no comparable baseline timing and Linux has 520. Both comparisons use a Windows baseline with different hardware and thread settings. Use these lists for triage only.

Research and Paint Mode both reported NOT STARTED on both systems, as in the baseline. The audit excludes those timings and fixed targets from the rankings. The reduced Linux run failed the 50k sphere Manifold union, omitted the Eigen Quad Remesh route and placed a window six pixels right and 27 pixels below the requested position on creation and move. Both sizes matched. Windows reported OIDN fallback during bake, lightmap quality and responsiveness. Manual checks also found no Linux UI upload measurement and no GPU splat measurement. These omissions and the window offsets lack automatic alerts. The four short Smart UV rows still trigger raw width warnings despite the corrected timing labels. Check individual source lines before interpreting alerts, since headings and inapplicable counters can also trigger review.

### Matched Windows runs

A is the archived p12rtc build with the [voter overlay](../tasks/0866-studio-baseline.md) matching db082145 sources. Binary reproducibility from a clean checkout remains unverified. B is 44891412. We requested four threads for shading and filters and eight for texture and deformation. Axis/plain runs on one thread. The filter heading always prints eight threads. The timed order was AA, AB, BA, AB, BA, AA in fresh processes and projects. The following medians use the four AB and BA pairs only. Max AA is the largest absolute difference within a baseline pair. The minimum and maximum differences are B minus A. Units are milliseconds except for dimensionless ratios. A consistent difference requires all four paired differences in the same direction beyond Max AA. Mixed includes differences inside the control range even if all four have the same sign. Timings alone do not establish output equality.

| Metric | Median A | Median B | Max AA | Min difference | Max difference | Direction |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| Toon | 40.120 | 36.245 | 9.240 | -6.830 | -0.900 | mixed |
| PBR | 39.660 | 39.750 | 8.310 | -0.670 | 1.430 | mixed |
| Toon/PBR | 1.006 | 0.922 | 0.028 | -0.207 | -0.013 | mixed |
| Axis | 567.100 | 558.280 | 7.750 | -12.170 | 4.970 | mixed |
| Plain | 348.140 | 349.700 | 8.110 | -3.290 | 7.650 | mixed |
| Axis/plain | 1.627 | 1.602 | 0.015 | -0.032 | -0.008 | mixed |
| Line Art | 47.665 | 50.785 | 12.190 | -2.590 | 8.250 | mixed |
| Edge Outline | 17.580 | 16.430 | 4.780 | -2.000 | 0.150 | mixed |
| Line/Edge | 2.948 | 3.133 | 0.183 | -0.088 | 0.506 | mixed |
| Texture 1024x8 | 143.030 | 133.545 | 1.270 | -10.350 | -6.930 | faster |
| Live | 261.260 | 249.570 | 3.140 | -20.480 | 9.950 | mixed |
| Image | 111.255 | 114.340 | 7.620 | -3.210 | 10.040 | mixed |
| Live/image | 2.314 | 2.189 | 0.133 | -0.345 | 0.038 | mixed |
| Bind | 264.815 | 274.545 | 1.760 | 4.750 | 31.970 | slower |

Line Art missed its timing limit in three of four B runs. Halftone and Hatching each missed twice. Both A control runs at positions 01 and 11 also reported filter timing issues.

### Eight-thread repeat

A second series used AA, BB, BA, AB, BA, AB, BB, AA. All 16 processes per workload (32 total) completed with stable executable hashes. The local records are in `C:/blab/targets-4489` for the first series and `C:/blab/controls-4489` for the repeat.

| Metric (ms) | Median A | Median B | Paired differences B minus A | Largest absolute AA or BB difference |
| --- | ---: | ---: | --- | ---: |
| Texture 1024x8 | 144.905 | 133.695 | -8.40, -8.93, -12.53, -11.33 | 4.11 |
| Bind | 269.595 | 267.255 | -10.12, +1.22, +15.52, +0.96 | 15.63 |

Both texture medians met 150 ms and B was faster in all eight pairs across the two series. Both builds missed the 200 ms initial bind target. The median paired bind difference in the repeat was +1.09 ms, within same-build variation. The initial slowdown did not repeat consistently. The native runner, procedural texture and Mesh Deform sources were unchanged between builds. Pre-link code sections for Mesh Deform and the job system also matched. These measurements do not isolate a code change. The bind check establishes success only. The [separate vertex comparison](0872-supplement.md#l-stair-clearance-and-output-comparisons) matched across builds.
