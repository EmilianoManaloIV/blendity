# Studio 1.2.1 supplemental verification

These checks extend the [registered survey](0872-studio.md) with focused cases from the [1.2.1 release plan](../tasks/0865-release-1.2.1.md). The findings support review. Release approval still depends on the integrated build, CI, hardware checks and owner review.

The native tests used isolated projects and the release objects from the Windows full-library and Ubuntu reduced builds of 44891412. The relevant sources matched 8dd43c8f after newline normalization. Windows used MSVC 14.51 without LTCG. The scratch programs supplied their own test entry points. Their assertions are separate from the standard suites and the 67 registered sections. The machine had a Ryzen 9 5900XT, RTX 4070 SUPER and RTX 3060 Ti. No timing comparison here establishes a change between versions.

## Model exchange in Godot

Godot 4.7.2 (ed1daf0bf) imported seven Y-up files from [the 0867 fixture](../../tests/test_assets.cpp) at d78d0ee7. The [exporter](../../src/scene/export.cpp) was unchanged through 8dd43c8f. We kept the sidecars with each format, used default headless editor import options and loaded the resulting resources in two new processes. Both produced identical measurements.

| Format | Copper metallic | Copper roughness | Chalk metallic | Chalk roughness |
| --- | ---: | ---: | ---: | ---: |
| Authored | 0.875 | 0.25 | 0 | 0.75 |
| GLB and glTF | 0.875 | 0.25 | 0 | 0.75 |
| FBX | 0 | 1 | 0 | 1 |
| OBJ | 0.4375 | 1 | 0.9375 | 1 |

All four preserved both material names, six signed corner and UV pairs, front-face orientation using Godot's clockwise winding and the two normal directions within [ADR 0194](../decisions/0194-model-interchange.md) tolerances. OBJ also restored the 1 × 1 texture with RGBA bytes 128, 64, 32 and 255. Godot warned that it ignored ambient light. Changing only Copper's Pm and Pr in a copy of the MTL left the reported material values unchanged. Changing only Ns to 750 and 500 produced metallic values of 0.25 and 0.5. Keep the Phong and OBJ conversions visible to users in [the export guide](../guides/projects.md#choosing-a-model-export).

GLB, glTF and FBX restored Root at Y −0.5 m and Child at the origin. Each of 24 split vertices had one unit influence, twelve per joint. At 0, 1/24 and 2/24 seconds, Child turned the up vector toward positive X by 0°, 45° and 90°. The Up shape advanced from 0 through 0.5 to 1. Side stayed at zero. We reconstructed positions from the imported bind poses, skin weights, shape deltas and sampled skeleton. The worst distance from the expected cube was under 0.000001 m across 216 samples. GPU skinning and live transport require separate checks.

## Continuous stair support

A Jolt CharacterVirtual capsule in a [Play physics world](../../src/scene/physics_jolt.cpp) traversed the straight, L and U layouts from [0871](../tasks/0871-compound-colliders.md). Each of nine treads rose 0.1875 m. The test used a 0.25 m step assist, gravity and horizontal commands at 1.25 m/s. It set the initial position once. Each center required support within 0.06 m horizontally and 0.03 m vertically.

| Flight | Moving ticks at 60 Hz | Moving ticks at 120 Hz | Unsupported moving ticks |
| --- | ---: | ---: | ---: |
| Straight | 431 | 818 | 0 |
| L | 423 | 813 | 0 |
| U | 424 | 811 | 0 |

Both runs passed 3,835 checks apiece. All six paths per run ended supported at 1.6875 m after 60 idle ticks. Jolt counts steep ground as support. The mesh had no renderer or manual collider. A distant kinematic object activated physics. The generated compound created one static body. Removing it before Play left no static bodies and the capsule fell below −1 m in half a second in every control. These synthetic stairs exercise a test walker. The [built-in PlayerController](../../src/scene/scene.cpp) moves the transform directly. Keyboard navigation, descent and generated Blockout flights remain separate.

## Emission and Preview Lighting

The [0873](../tasks/0873-emission.md) amber panel illuminated a neutral receiver against a dark environment. The camera looked down from between the two surfaces. Two runs of the [path tracer](../../src/render/pathtracer.cpp) passed 6,560 checks each. The 16 × 16 linear output used no denoising. The 2,048-sample CPU reference at strength two returned mean RGB (0.13554862, 0.05851915, 0). Both cards rendered each of eight Vulkan cases at 512 samples per pixel. Each case required GPU submissions, the requested sample count, zero CPU samples and no reported device error.

- For zero and one bounce the two GPU means for red and green were within 0.009% and 0.084% respectively of the CPU reference. Blue stayed zero. Doubling strength doubled the two nonzero channels within 0.001%.
- Black texels, zero strength and full occlusion returned zero at printed precision. Moving the panel farther away reduced illumination. Enlarging it increased illumination. The independent area integral in [the bake test](../../tests/test_lighting.cpp) covers incident light. The camera also sees the receiver's material response.

For the separate Preview Lighting test each Scene view passed 39 checks. The CPU and RTX 4070 SUPER displayed red, green, black and restored red. Each state reached 256 samples with the expected scene key. The mean displayed channels across 3,600 receiver pixels agreed within 0.034 on a 0–255 scale. Restoring red reproduced the original key and colors. The display can include overlays. [Preview baking](../../src/editor/lighting.cpp) selects its device independently. Realtime voxel GI and OptiX remain unverified here.

### Startup controls

One standalone headless GPU test outside the controlled windows took 75.116 seconds. The delay did not recur. Two controlled windows each ran four pairs in AB, BA, AB, BA order with CPU controls before and after. A used an empty application cache directory. B supplied the original run's raster pipeline cache. The operating system and driver caches were left intact. Every process used a new profile. All 20 processes passed all 39 checks.

| Series | Median GPU open A | Median GPU open B | Median process A | Median process B |
| --- | ---: | ---: | ---: | ---: |
| Initial | 919 ms | 249 ms | 1,712 ms | 995 ms |
| Repeat | 790 ms | 227 ms | 1,401 ms | 828 ms |

The repeat verified [cache acceptance](../../src/render/gpu_raster.cpp) in every B process and absence in every A process. Individual pipeline reuse was unmeasured. [GPU open](../../src/editor/gpu_views.cpp) measures synchronous headless Raster creation inside the first step. The remaining eleven steps combined had a median of 214 ms in both repeat groups. The slowest controlled Vulkan process took 1.76 s. These results leave the earlier delay unexplained.

## Reflection costs

A Windows CPU [deferred view](../../src/editor/render_view.cpp) at 384 × 256 alternated Scene and Game on one target with four threads requested. A red cube moved in front of three adjacent mirrors. A uniform stored probe was optional. Each view selected the two largest visible surfaces when planar reflection was active. Moving the cube changed their relative visible areas. The test checked the sum of composited pixels, red reflection when the central mirror was selected, blue light from the probe and preservation of the requested quality. The peak temporary target size covers a single capture. Working set includes process startup through the sample.

Both timing windows recorded six quiet samples and zero interference flags. The first series used 13 cases in forward and reverse order. The inactive control medians ranged from 2.50 to 2.92 ms and probe-only medians from 4.49 to 6.02 ms. Mixed medians at 96, 192 and 384 pixels were 6.87, 8.82 and 9.60 ms. Given this variation we repeated three shuffled blocks and their reverses with seed 874. The table reports only the repeat. Each row pools 180 draws after six warmups per process. P95 uses nearest rank. In the cycling case quality changed after each Scene and Game pair.

| Mode | Edge setting | Median ms | P95 ms | Worst ms | Median planar ms | Peak target bytes | Peak working set bytes |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Off | 96 | 1.87 | 2.008 | 2.147 | 0.0 | 0 | 60334080 |
| Off | 192 | 1.896 | 2.138 | 2.635 | 0.0 | 0 | 60395520 |
| Off | 384 | 1.883 | 2.025 | 2.354 | 0.0 | 0 | 60321792 |
| Probe | 96 | 4.047 | 4.209 | 4.329 | 0.0 | 0 | 60465152 |
| Probe | 192 | 4.003 | 4.127 | 4.336 | 0.0 | 0 | 60375040 |
| Probe | 384 | 4.033 | 4.244 | 5.245 | 0.0 | 0 | 60375040 |
| Planar | 96 | 3.787 | 4.111 | 6.991 | 1.848 | 172032 | 60551168 |
| Planar | 192 | 3.916 | 4.305 | 4.705 | 1.963 | 688128 | 61140992 |
| Planar | 384 | 4.335 | 4.581 | 4.899 | 2.401 | 2752512 | 63107072 |
| Mixed | 96 | 5.9 | 6.202 | 6.572 | 1.845 | 172032 | 60596224 |
| Mixed | 192 | 6.008 | 6.397 | 6.912 | 1.96 | 688128 | 61186048 |
| Mixed | 384 | 6.492 | 6.815 | 7.741 | 2.424 | 2752512 | 63180800 |
| Mixed | Cycle | 6.131 | 6.704 | 6.968 | 1.981 | 2752512 | 64192512 |

Across both series 104 processes passed 45,136 checks. None of the 3,120 post-warmup draws exceeded 16.7 ms. These durations omit UI and display presentation. The [hardware fallback check](../tasks/0874-reflections.md) covers a different path.

## Motion and recovery

The [0879](../tasks/0879-motion-layers.md) playback case used sixteen named starter mannequins scaled from 1.00 to 1.30. Each walked for 30 frames with twelve upper-body wave tracks at weight 0.1. Both feet and hips stayed within 0.00001 m of the unlayered sequence. Muting each layer position across all characters in turn changed every mannequin's right-hand trajectory. The smallest peak difference was 0.0285756 m. Soloing the last track matched a single-overlay reference at the four sampled points per rig. The source clips retained their serialized form. Each Windows and Ubuntu run passed 11,135 checks. Ordering between different gestures remains unmeasured.

The two Windows runs each passed another 21,626 checks on [0876 recovery](../tasks/0876-body-recovery.md). We sampled two reopened clips at 30 Hz for 60 seconds. Maximum upper-joint swing was 15.5744° without impact and 16.9638° with impact. Twist was zero at printed precision. The peak separation between the two upper-bone tip positions over frames 10 through 30 was 0.086291 m. The largest single step with impact was 0.0346949 m. The final step and residual separation rounded to 0.000000 m, satisfying the [final drift criterion](../decisions/0198-motion-validation.md).

For the two one-metre bones we reconstructed the bottom of each [capsule](../../src/scene/ragdoll.cpp) from its midpoint, projected cylinder half length and radius. The clip-derived floor was at −0.08920620 m. Minimum clearance across the impact clip was 0.00000042 m, effectively contact. No sampled frame went below the floor. This diagnostic does not establish skin clearance or contact between samples.

## L-stair clearance and output comparisons

The exact Blockout case at seed 442 has a closed, positive-volume mesh. Faces 6 and 7 on the wall oppose riser 121 across a measured 56.80 to 57.29 micrometre gap. The input transforms predict 57.32 to 57.42 micrometres. The [overlap test](../../src/scene/mesh_tools4.cpp) reports both pairs within its 67.57 micrometre tolerance. The warning remains useful. The two tiny faces at the base and one unresolved region also remain. Decreasing wall thickness by 20 micrometres cleared all three counts, as did nearby seeds 440, 441, 443 and 444. No geometry or tolerance changed.

The archived p12rtc and fullui121 Windows objects from the [paired survey](0872-studio.md) also ran separate output checks. These measurements carry no timing claim.

- Mesh Deform produced byte-identical positions for 20,002 vertices in six processes with requested thread limits of one and eight. The maximum error from the intended Y stretch was below 0.000000114 m. Moving one cage vertex changed the result. Editing an input position then matched a fresh bind. The original 200 ms target is still open.
- Eight-layer Bricks produced identical albedo, normal, roughness and height maps at 256 and 1024 pixels per side with one and eight threads. All 192 captures matched their corresponding buffers, including selected float planes and live samples of height and normals. The three-layer [1080p reference](../tasks/0866-studio-baseline.md) matched both image and live hashes at one, four and eight threads. The two modes differed at 1,280,208 pixels.

## Evidence locations

Local Hub directories preserve the harnesses, settings, outputs and receipt hashes. The independent reviews checked the logs against the cited implementations.

| Work | Directory under `C:/blab` |
| --- | --- |
| Godot interchange | `join121/build/godot0867` |
| Blockout clearance | `seed442-0872` |
| Vertex comparison | `hub-bind-0872` |
| Texture and frame comparisons | `hub-tex-0872`, `hub-frame-0872` |
| Stair traversal | `hub-stairs-0871` |
| Camera and preview | `hub-emission-0873`, `hub-preview-0873` |
| Startup controls | `preview-timed-0873`, `cache-timed-0873` |
| Reflection matrix | `hub-timed-0874` |
| Crowd and impact | `join121/build/crowd121`, `join121/build/long121` |
