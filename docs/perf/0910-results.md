# Blendity 1.2.2 verification record

## Comparison status

The [integration index](0880-index.md) uses provisional 1.2.1 revision 1f28e7e1. These are development checks. Release comparisons, long-term memory attribution and final packaging remain open.

| Filter | Group | Full Windows | Reduced Windows | Reduced Linux |
| --- | --- | ---: | ---: | ---: |
| 0883 | assets | 15 | 15 | 15 |
| 0884 | editor | 37 | 37 | 37 |
| 0885 | hci | pending | 133 | pending |
| 0886: | editor | 16 | 16 | 16 |
| 0887 | modeling | 1273 | pending | 1273 |
| 0888 | modeling | 3441 | pending | 3441 |
| 0890 | modeling | 16 | 16 | 16 |
| round 891 | sculpt | 19 | pending | pending |
| painterly brush | editor | 24 | 24 | 24 |
| 0892 | render | 12 | pending | pending |
| uv: Smart UV | modeling | 18 | pending | pending |
| uv: LSCM | modeling | 201 | pending | pending |
| visibility: large | render | 30 | pending | pending |
| 0895 | gpu | 25 | 31 | 31 |
| 0896 | render | 13 | pending | pending |
| 0897 | render | 33 | pending | pending |
| 0898 bake | lighting | 290 | 290 | 290 |
| 0899 | lighting | 96 | pending | pending |
| 0900 | animation | 5354 | pending | pending |
| 0901 | physics | 7368 | pending | pending |
| 0902: | assets | 38 | 38 | 38 |
| 0903 | editor | 29 | 29 | 29 |
| 0904 | livelink | 63 | pending | pending |
| 0905 | editor | 15 | 13 | 13 |
| 0906 | assets | 229 | pending | pending |
| 0908: | editor | 34 | 34 | 34 |
| 0908: | animation | 29 | pending | 29 |
| 091 | modeling | 834 | 834 | 834 |
| Push/Pull | modeling | 44 | 44 | 44 |

Numbers are passing assertions in the named candidate runs. Filters can overlap. On a scratch project, set BLENDITY_TEST_FILTER to the first column and run blendity_tests --group followed by the second column. Use a fresh preferences directory, project, cache and trash for each process. Windows used MSVC 14.51 and disabled LTCG for development. Reduced runs used BLENDITY_NO_LIBS. Linux ran under WSL. Early checks reused unchanged objects. Rerun with clean builds at the release revision.

## Wider verification

The full lighting group exposed seven failed assertions on both Windows builds. The measured variance had been released before callers could inspect it. Revision d36c15da restores that lifetime. The entire lighting group then passed 10,430 full Windows, 10,371 reduced Windows and 10,373 reduced Linux checks. No tolerance changed.

The two Windows GPU comparisons reproduced on 1f28e7e1 and the joined build. The [shadow checks](#viewport-shadows) below cover the fixes.

The command sweep recognized 235 verbs. The widget baseline passed with no new omissions. The strict widget check still failed with 169 labels lacking direct coverage. All 185 manual references were cited. Both books compiled. The direct face instructions and profiler examples were checked visually in the rendered pages.

## Viewport shadows

The two Windows GPU failures reproduced on 1f28e7e1 and 1d3f836c. Tests 0915 and 0916 isolate depth bias and projection respectively. The GPU now sets bias to 1.5 depth texels and shares the CPU's checked projection for eligible viewport casters. Final renders keep the exact projection. The material tests, camera, CPU reference and tolerances are unchanged.

| Variant on 1d3f836c | Normal map within 3 | Tilted local axis within 3 |
| --- | ---: | ---: |
| Original | 97.31% | 98.89% |
| Bias only | 97.61% | 99.14% |
| Projection only | 97.68% | 99.68% |
| Both | 99.98% | 99.99% |
| Required | 97.50% | 99.00% |

Each target used seven GPU views and zero CPU fallbacks. Mean absolute differences fell from 0.406 to 0.191 levels over 73,613 samples and 0.330 to 0.219 over 43,134 samples. None of the other printed rows regressed. With BLENDITY_GPU_DIFF_DIR set per isolated filter, the bright differences on the underside of the sphere and the cube's shadow edge disappeared from the amplified difference images. The sphere retains the CPU's fine self-shadow pattern. A grid difference near the horizon remains outside the cube.

After the shadow changes, the full Windows GPU, render and editor groups passed 2,762, 40,921 and 5,660 checks. Reduced Windows passed 225, 40,800 and 5,632. Reduced Linux passed 226, 40,815 and 5,651. The two new tests passed 14 checks under Linux ASan and UBSan. Reduced builds only cover host-side behavior and fallback where GPU support is absent.

## First-use measurements

Windows full builds of 1f28e7e1 (A) and 1d3f836c (B) ran the full cold_first_use survey with four threads, matching hashes for 39 SPIR-V files and fresh project, settings, cache and temporary directories in each process. Order was AA, AB, BA, AB, BA, AA. The four mixed pairs provide the medians. The largest absolute difference between the two sides of either AA pair estimates repeat variation. Negative B minus A values mean less time.

| Edit Mode | First A ms | First B ms | First B minus A range ms | First AA variation ms | Second A ms | Second B ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Grid | 129.45 | 25.90 | −134.9 to −95.3 | 12.0 | 135.05 | 26.0 |
| Array | 129.55 | 23.40 | −119.9 to −95.3 | 6.1 | 124.95 | 23.5 |
| Spin / Lathe | 123.40 | 126.10 | −6.7 to +13.0 | 0.5 | 120.85 | 123.3 |

Grid and Array improved beyond the observed AA differences in all four pairs for both invocations. Spin / Lathe still exceeds 100 ms and its paired differences have both signs. The Render window also exceeded 100 ms on first use (218.15 to 219.10 ms). The survey measures command and frame work on its fixture. Separate geometry and history checks cover correctness. Sustained dragging, other projects and the final package need their own checks.

The 0917 follow-up repeated the same four-thread protocol against 3e62db8d with only the dense overlap scheduling change in the stress executable. It used the same clean object bank except for mesh_tools4, identical shader hashes and zero competing build or test samples.

| Spin / Lathe | Before ms | After ms | Paired change ms | AA variation ms |
| --- | ---: | ---: | ---: | ---: |
| First | 127.05 | 74.50 | −62.8 to −49.1 | 3.9 |
| Second | 123.55 | 73.15 | −60.3 to −46.9 | 10.2 |

All four first uses were between 73.5 and 76.3 ms. The 100 ms target was met, while the 50 ms stretch goal remains open. The full vertex and edge overlap lists matched the reference on both passes. The survey includes the redraw and does not exercise sustained dragging. First use of Duplicate rose from 25.45 to 28.35 ms and Similar Area from 1.75 to 2.10 ms. Both increases exceeded the observed AA variation in all four pairs. Neither repeated on second use. The Render window remains above 100 ms.

## Full stress sweep

All 67 sections ran on the Windows full build at 1d3f836c before the shadow fixes. The same reserved window as the paired survey recorded zero competing build or test samples. Each section ran in its own project and process with four threads. The runner returned 2 with 47 complete, 20 for review and zero process failures. Its review filter also matches headings and intentional skips. A complete section can still have slow rows.

- The operations inventory ran 1,062 cases. Only GPU listing (235.1 ms) and the frame after texture uvgrid (53.0 ms) exceeded 50 ms. The inventory excludes 32 verbs.
- The 100-piece interior took 15.22 ms through first draw after a move on the crisp path. Field cells of 0.2, 0.1 and 0.05 took 51.08, 210.81 and 927.34 ms. The last two miss 100 ms. The seed 442 Stairs L overlap reproduced.
- Eight procedural layers at 1024 square took 246 ms against 150 ms. Live Shading and axis shading missed their relative targets. Mesh Deform binding took 488 ms against 200 ms. Deformation took 2.80 ms against 5 ms.
- The 100k-face paint preview recorded no changed albedo. Release to committed surface took 177.60 ms. Research and Paint Mode were marked not started in cold first use. These rows cannot establish responsiveness.
- Follow-up 0927 measured the Research shortcut to Learn > References and Paint entry after surface preparation. Both attempts succeeded for each action on full and reduced Windows and reduced Linux (WSL). The CSV matched the Markdown in each run. The shared host and changed setup preclude a speed comparison. This does not test stroke feedback or surface commit time.
- Review flags also include skipped large reference operations, use of the A-Trous lightmap fallback and existing overlap cases. Recheck affected routes on the release candidate. This run does not establish application-wide gains.

## Live paint feedback

[0918](../tasks/0918-preview.md) replaces the ambiguous texture-pointer probe. The comparison used the same survey on 9ff21732 (A) and with [0919](../tasks/0919-paint-mips.md) (B). Both used four threads, matching 39 shader hashes, the full 100k-face sphere survey, independent processes and fresh projects. The locked ABBA run recorded no competing builds or tests. The second stroke in each run used a separate editor and waited for its own surface before pressing.

| Run | Press immediate ms | Press warm ms | Median immediate ms | Median warm ms | Release immediate ms | Release warm ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| A1 | unseen | unseen | 13.0 | 12.0 | 157.61 | 209.75 |
| B1 | 73.37 | 59.77 | 47.3 | 46.0 | 206.25 | 167.52 |
| B2 | 63.81 | 60.07 | 46.8 | 46.7 | 185.09 | 150.96 |
| A2 | unseen | unseen | 12.1 | 12.4 | 207.98 | 166.18 |

All eight strokes changed coverage on 41 of 41 frames and reported about 105k painted texels. Only B showed the red dab on the first measured frame in both routes. B also exceeded the continuous drawing budget in both routes. Median stroke cost rose from 12–13 to 46–47.3 ms. Release latency overlaps across runs. Treat this as a feedback correctness fix with a measured cost. Further work is needed on continuous redraw, large layered assets and physical display latency.

### Live paint after 0919

We compared 6eee899b (A), [parallel mip updates](../tasks/0921-mips.md) alone (M), [interior sampling](../tasks/0922-sampling.md) alone (S) and both changes (B). Each process drew on a fresh 100k-face sphere with four CPU threads. The diagnostic used matching Windows release objects and shaders, a warm surface, 41 stroke frames and one release. In a separate untimed comparison, RGB, depth and object ID matched A byte for byte across all 42 frames at 979 × 506 for each variant. No image dumps ran during timing.

The isolated window ran AA, AMBS, SBMA, ASBM, MBSA, AA with no recorded interference. Values below are medians of the four run medians in the mixed blocks, in milliseconds. Control spread is the larger absolute difference between consecutive A runs at either end.

| Measurement | A | M | S | B | Control spread |
| --- | ---: | ---: | ---: | ---: | ---: |
| Warm stroke frame | 46.52 | 45.34 | 43.71 | 41.97 | 1.17 |
| Shading within frame | 22.97 | 22.80 | 19.85 | 19.97 | 0.42 |
| Refresh 4 of 1024 rows | 0.062 | 0.052 | 0.054 | 0.053 | 0.013 |
| Refresh 160 rows | 1.85 | 1.29 | 1.86 | 1.23 | 0.45 |
| Refresh 1024 rows | 11.70 | 4.14 | 11.88 | 3.99 | 1.30 |

B took 3.31 to 5.65 ms less per frame than A across the four blocks. M alone improved both larger refresh probes in every block. Its frame difference was within control spread in two blocks. S alone improved shading in every block. The separate randomized sampling probe had noisy controls, so we draw no conclusion about general texture throughput. The four-row result is also within noise. The frame cost still exceeds the 16.7 ms target.

[Snapshot accounting](../tasks/0920-memory.md) estimates private paint buffers at dispatch until the editor releases the surface job. A fully populated 1024² image adds about 13 MiB per copy and a 4096² image about 208 MiB, plus the image object. The estimate excludes allocator overhead and subsequent worker loads. It does not explain the endurance drift by itself.

The unmodified sculpt and paint survey then compared the incremental baseline with a clean Windows build including all three changes. The ABBA window held all build locks and recorded no interference. All 39 shader hashes matched. The first dab appeared on all eight strokes. All eight changed coverage on 41 of 41 frames, with about 105k painted texels per stroke.

| Run | Press immediate ms | Press warm ms | Median immediate ms | Median warm ms | Release immediate ms | Release warm ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| A1 | 65.44 | 65.06 | 48.0 | 47.6 | 182.72 | 209.97 |
| B1 | 64.38 | 54.72 | 42.7 | 42.9 | 148.82 | 168.61 |
| B2 | 57.83 | 56.04 | 43.2 | 42.1 | 202.57 | 205.43 |
| A2 | 64.22 | 53.81 | 49.8 | 47.4 | 190.22 | 159.49 |

Both candidate medians were lower in each route. With two runs per build and overlapping times, first press and release remain inconclusive. This is one CPU workload.

Windows full and dependency-free release groups passed respectively (editor 5,667 and 5,639 checks, render 41,578 and 41,457, GPU 2,820 and 225). The first Windows editor runs used scratch directories inside a checkout. Project Git correctly rejected nested initialization, causing 20 failures per run. Moving scratch outside the checkout resolved all 166 focused Project Git checks and both editor groups without changing any safeguards. The incremental dependency-free Linux release passed editor (5,658) and render (41,472). The 147 new checks also passed under Linux ASan and UBSan with leak detection disabled.

### Dense brush projection

[0924](../tasks/0924-dabs.md) distributes screen projection and keeps paint writes in order. The Windows comparison used 8e786862 (A) and the change (B) on the same four-thread CPU path. An isolated window held both Windows build slots and the Linux lock with no recorded interference. The two diagnostics shared the same object files except for paint.cpp. Each size ran AA, AB, BA, BA, AB, AA in fresh processes on a warm surface. Each column below shows the median of four run statistics from the mixed pairs. Spread is the larger absolute difference of the opening and closing A pairs for the median frame.

| Sphere and brush | Worked | A median ms | B median ms | Spread ms | A p95 ms | B p95 ms | A longest ms | B longest ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 100k faces, one-third radius | 41/41 | 41.05 | 38.05 | 2.00 | 48.60 | 44.05 | 52.30 | 49.95 |
| 2k faces, one-third radius | 41/41 | 28.75 | 28.55 | 0.70 | 32.55 | 31.80 | 40.05 | 42.55 |
| 100k faces, full radius | 9/41 | 84.00 | 80.20 | 4.30 | 98.25 | 97.95 | 98.25 | 97.95 |

The standard dense stroke improved by 2.1–3.8 ms in each pair. Median UI time including dabs fell from 14.60 to 11.19 ms. Only frames with changed coverage contribute to the table. The broad brush saturated much of the surface early, leaving nine such frames. Small and broad median differences stayed within control spread. No speedup is claimed for either. In separate untimed runs all 42 frames of RGB, depth and object IDs matched byte for byte for each route, as did the seven committed paint buffers. The standard dense route also matched at one thread.

The unmodified sculpt and paint survey compared an incremental baseline and clean candidate in ABBA order with 39 matching shader hashes. The press showed a changed preview and release reached a fresh committed surface on all eight strokes. All eight changed coverage on 41 of 41 frames and painted about 105k texels.

| Run | Press immediate ms | Press warm ms | Median immediate ms | Median warm ms | Release immediate ms | Release warm ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| A1 | 56.94 | 54.93 | 43.3 | 42.2 | 174.81 | 188.32 |
| B1 | 60.66 | 49.10 | 40.1 | 38.6 | 194.17 | 200.89 |
| B2 | 57.76 | 49.69 | 39.5 | 38.7 | 176.26 | 182.23 |
| A2 | 58.82 | 54.15 | 43.5 | 43.1 | 189.55 | 171.24 |

The median fell in both routes but remains above 16.7 ms. Immediate press and release times overlap. These two pairs do not establish a general improvement in first use or release latency.

## Endurance and recovery

[0925](../tasks/0925-endurance.md) adds a repeatable check of the two-hour receipt. Run `py -3 -B tools/endurance_122.py <completed-soak-directory>`. The first and last windows are 600 seconds each. Ten equal intervals cover the time between them, including any final-cycle overrun. The report uses the median of the recorded samples per interval. These are process working set measurements. An entry count cannot attribute resident bytes to a layer, a cache or the Console.

The historical 4f93c073 receipt has 7,130 samples. An independent calculation matched the first 592 samples' median of 403,517,440 bytes and the last 595 samples' median of 464,920,576 bytes, a rise of 61,403,136 bytes (58.56 MiB). Peak working set was 482,467,840 bytes. The longest gap was 1.344 seconds. The report returned 2 because this version recorded no retained message counts. A pending receipt was rejected. All 11 analysis tests and 12 collector tests passed on Windows and Linux.

The two-hour Windows run at 4f93c073 completed 5,364 cycles and 171,650 checks without failures. Each cycle constructed a new editor in the same process. The first and last ten-minute median working sets were 384.8 and 443.4 MiB. Peak was 460.1 MiB. This predates the variance lifetime and paint fixes. A follow-up at 1d3f836c passed 6,402 checks over 200 cycles. Console history reached 6,206 messages. Attribution of the working set growth remains open.

A third scratch rollback at 1d3f836c restored all 350 prior files byte for byte. The 79 differing pixels were confined to the frame and status readouts (45 and 34 pixels). Both displayed 1.5 instead of 1.4 ms. This used the installed 1.2.1 bridges in a copy. Final packaging remains unverified.

### Console history on first frame

[0923](../tasks/0923-console.md) removes one source of repeated allocations when 0908 constructs successive editors. A Windows diagnostic compared 38d1cae7 (A) with 0923 (B) using the same headless fixture, four threads and matching shaders. Each process seeded either zero or 100,000 extra messages of 128 bytes, stepped ten Hierarchy-only editors, opened Console in the last and exercised the joined dense edit and project switch. Each history length ran AA, AB, BA, BA, AB, AA. All 24 processes passed 34 workflow checks each.

| With 100,000 extra messages | A local lines | B local lines | A estimated bytes | B estimated bytes |
| --- | ---: | ---: | ---: | ---: |
| Hidden Console, first frame | 100,001 | 1 | 21,036,368 | 192 |
| Dense edit, first frame | 100,003 | 1 | 21,036,400 | 48 |
| Project switch, first frame | 100,038 | 1 | 21,038,480 | 80 |
| Console opened | 100,002 | 100,002 | 21,036,400 | 19,200,256 |

These counts were stable across the four mixed pairs. The estimate includes local vector capacity and external string capacities including terminators on this MSVC build. It excludes allocator overhead and the shared process log. With no extra messages both Hierarchy-only editors held one entry and 160 bytes at first frame.

Opening the Console now pays the deferred copy cost. In the large fixture, observed median time on the opening frame went from 1.60 to 9.23 ms and the hidden first frame from 5.38 to 0.25 ms. The monitor recorded one build or test process in each of six samples. It counts the test executable itself and did not record identities, so these times are diagnostic only. Acceptance is based on the direct storage counts and restored history. New messages still accumulate. The measurements cannot establish a reduction in two-hour working set growth.

## Comparison findings

The four-strip UV fixture failed 49 assertions with the previous UV implementation. Packing the solved charts directly preserved the seams and passed all 201 checks.

The Windows geometry comparison used the full 1f28e7e1 build and the joined editor and stress sources at 4f93c073. Each section ran in its own scratch directory with four threads. For example, run `blendity_stress --only modifiers_ngon --threads 4 --out <fresh directory>`. Repeat for each section below. Runs under load establish structural results only.

| Section | 1.2.1 | 1.2.2 development |
| --- | --- | --- |
| modifiers_ngon | 11,540 mixed operations and 510 shape builds, zero problems | Same counts, zero problems |
| curved | 5,032 operations, six problems, 67 overlaps | 5,032 operations, zero problems, 66 overlaps |
| pushpull | 26,620 operations, zero problems, 394 overlaps | Same totals, zero overlap checks skipped |
| editor_fuzz | 6,000 frames, zero stale pictures or missed changes | Same outcome |

The mixed modifier sweep covers many tools. The separate 091 modeling filter exercises the three new face tools. See [the overlap investigation](../tasks/0888-geometry.md) for the instrumented Push/Pull comparison. Existing overlaps remain open.

At a Field cell size of 0.1 the four-wing Blockout control reused three clusters on each of eight edits. The connected rooms rebuilt one cluster on every edit and exceeded the 100 ms goal under load. The L stair 442 exact case still reports two tiny faces, two flagged pairs and one unresolved region. See [the reproduction steps](../tasks/0889-blockout.md). Repeat the time measurements in isolation.

The [0926 replay](../tasks/0926-stairs.md) checked both faces of each flagged pair along both normals. Wall 6 and riser 121 had projected gaps of 56.80 and 56.81 micrometres. Wall 7 and the same riser had gaps of 56.34 and 56.81 micrometres. The existing 67.57 micrometre warning distance covers both pairs. The two tiny triangles come from a narrow strip whose four-corner outline lost two corners in the validation pass. The fallback kept the original triangles. This explains the unresolved region without changing the mesh or suppressing the warning.

## Direct face editing

In Edit Mode choose Face selection. The three operations work on polygon meshes.

- **Select Surface** follows a connected flat patch across triangle edges and material slots. It keeps the authored boundaries and leaves disconnected islands alone. Use Select Coplanar when you also want disconnected matching faces.
- **Offset Face** moves a full planar cap or free patch. Drag or enter a signed distance in local units. Confirm with Enter or click. Escape cancels. Adjust Last changes the distance. On a tapered solid each corner follows the intersection of the original wall planes. A move may be refused when a wall would collapse or another surface might intersect.
- **Delete and Heal** removes one convex cap with a ring of straight perpendicular quad walls on a closed solid. Select the top of a raised detail or the floor of a pocket. The restored patch stays selected. Split walls, tapered pockets and ambiguous repairs are unsupported.

## Rollback rehearsal

On 2026-12-21 the Windows scratch rehearsal copied the installed editor and runtime files, including four 1.2.1 bridges, excluding earlier deployment backups. The working copy ran the prior editor, then the full development build, then the restored prior editor. Each launch used an isolated project, preferences, cache and trash and the same 960 × 540 Blockout fixture. No user installation changed.

The prior and restored executable SHA-256 was `305c2402916dd596146009a68daf26f8f7e0f9bb10e34da09a79b6533c7af059`. The intermediate executable was `25fba044bc6c96ba4f62ed4479c03afccbe9ea6ad3fa6e1b01437ee796f4c032`. All 350 files matched after restoration. Exit 2 requested visual review. Of 81 changed pixels, 47 were in the frame time and 34 in the status bar. Visual review confirmed the numbers changed from 1.2 to 1.5 ms. This first rehearsal predates the measured variance lifetime correction.

A second rehearsal used the clean d36c15da build with executable SHA-256 `045818b87e467509958551eb9cb1ca5cac8edabb3b39a28521c4f87e72611eb0`. Again all 350 prior files matched. Exit 2 led to visual review of the 137 changed pixels. The frame readout accounted for 80 and the status bar for 57, both changing from 2.1 to 1.4 ms. Repeat on the packaged release with its own bridge versions and installer.

Before updating, keep a complete independent copy of the prior package including shared dependencies and bridges. Launch the prior version in scratch and capture a deterministic view. Apply the candidate to a separate working copy, smoke-test the application and receivers, restore the prior package, launch it again with the same fixture and capture the same view. Keep the original backup until the review is complete.

```text
py -3 -B tools/check_rollback_122.py prior-package restored-package prior.png restored.png
```

The checker compares relative file names and SHA-256 hashes, then decoded RGB pixels. Alpha and metadata are outside its comparison. Exit 0 requires a match. Exit 1 indicates failure. Only for the 960 × 540 Blockout fixture, append `--blockout` to classify differences in the four numeric cost fields. Exit 2 still requires human review of both images. Any changed file or any pixel outside those fields fails.

The prior 0865 rehearsal retained only 120 changed files in its saved subset. Reconstructing the original from the matching package cache and saved bridges gave 231 matching files. Of 518,400 pixels, 171 differed. Visual inspection located 40 in render time, 48 in frame time, 47 in shading time and 36 in the status bar. None were outside the numeric fields. The checker returned 2. This explains the earlier capture only. Repeat the complete sequence on the actual 1.2.2 candidate.
