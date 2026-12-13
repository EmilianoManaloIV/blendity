# Licenses

Blendity's own source code is **GPL-2.0-or-later**, the same as Blender (`../LICENSE`).

It also compiles in a few libraries that Blender itself bundles. They are copied unmodified from the Blender tree into `extern/`:

| Library | Used for | License | Blender location |
|---|---|---|---|
| [ufbx](https://github.com/ufbx/ufbx) v0.20.0 | FBX import | MIT (`ufbx-MIT.txt`) | `extern/ufbx` |
| [fast_float](https://github.com/fastfloat/fast_float) 5.0.0 | fast, exact float parsing in the scene loader | MIT (`fast_float-MIT.txt`) | `extern/fast_float` |
| MikkTSpace (Blender's C++ port) | tangents for normal maps | Apache-2.0 (`Apache-2.0.txt`) | `intern/mikktspace` |
| Hosek-Wilkie sky model | physical sky | BSD-3-Clause (`BSD-3-Clause.txt`) | `intern/sky` |
| Nishita sky's multiple scattering (`extern/sky/source/sky_multiple_scattering.cpp`, Fernando García Liñán and Blender Authors) | the sun's light through the atmosphere (round 542, task 0522) | MIT (`MIT.txt`) | `intern/sky` |
| [QuadriFlow](https://github.com/hjwdzh/QuadriFlow) 27a6867 (Blender's patched copy, Boost's max-flow replaced) | quad remeshing (task 0241); with it LEMON 1.3.1 (Boost Software License 1.0) and pcg32 (Apache-2.0); pss (Intel, BSD-3-Clause) is in the copy but not compiled | BSD-3-Clause (`quadriflow-BSD-3-Clause.txt`, the text of `extern/quadriflow/LICENSE.txt` - Blender's README.blender says MIT, the file is BSD-3; `extern/quadriflow/3rd/lemon-1.3.1/LICENSE`) | `extern/quadriflow` |
| cuew (CUDA Wrangler) | loads NVIDIA's CUDA driver at run time (builds with OptiX: the Windows and Linux installers since task 0169) | Modified Apache 2.0 (`cuew-Apache-2.0.txt`) | `extern/cuew` |
| NVIDIA OptiX's loader (`optix_stubs.h`, `optix_function_table_definition.h`) | compiled into builds with OptiX's headers - the Windows and Linux installers since task 0169 (ADR 0054; ADR 0037 before it) | BSD-3-Clause (`OptiX-BSD-3-Clause.txt`) | (NVIDIA's `optix-dev` headers, fetched at build) |
| The OptiX kernel's PTX (`src/render/optix/optix_kernel_ptx.h`) | Blendity's own GPL kernel compiled with NVRTC against NVIDIA's OptiX device headers (their `_optix_*` intrinsic calls), committed (task 0169, ADR 0054) | GPL-2.0-or-later (Blendity's), the device headers' calls NVIDIA's | `src/render/optix_kernel.cu` |

Monocypher 4.0.3 provides collaboration identity signatures. The vendored source uses the BSD-2-Clause option. [Upstream license and credits](Monocypher.md)

## Blender's prebuilt libraries (optional)

When `blender/lib/<platform>` exists next to this project, the build scripts link Blender's own prebuilt libraries and copy their runtime files next to the executables. Those are the DLLs in `dist/windows`, `dist/linux/lib/*.so*` and the OpenColorIO config in `datafiles/`. Builds without that folder (or with `BLENDITY_NO_LIBS=1`) contain none of this code. Versions and licenses come from Blender's `build_files/build_environment/cmake/versions.cmake`. The license texts are copied from Blender's `release/license/`.

| Library | Version | Used for | License |
|---|---|---|---|
| [Embree](https://github.com/RenderKit/embree) | 4.4.1 | path tracer ray casting | Apache-2.0 (`Apache-2.0.txt`) |
| [OpenImageDenoise](https://www.openimagedenoise.org/) | 2.5.0 | path tracer denoising | Apache-2.0 |
| [oneTBB](https://github.com/uxlfoundation/oneTBB) | 2022.3.0 | job system; since round 419 (ADR 0112) also the memory allocator of the Windows build (`tbbmalloc_proxy`, as Blender's own build uses it) | Apache-2.0 |
| [Eigen](http://eigen.tuxfamily.org) | (commit 8a1083e) | LSCM sparse solver (header-only) | MPL-2.0 (`MPL-2.0.txt`) |
| [OpenSubdiv](https://graphics.pixar.com/opensubdiv) | 3.7.0 | optional Catmull-Clark backend | TOST-1.0, Apache-2.0 based (`TOST-1.0.txt`) |
| [OpenEXR](https://github.com/AcademySoftwareFoundation/openexr) + [Imath](https://github.com/AcademySoftwareFoundation/Imath) | 3.4.10 / 3.2.2 | EXR read/write | BSD-3-Clause (`BSD-3-Clause.txt`) |
| [OpenJPH](https://github.com/aous72/OpenJPH) | 0.25.2 | runtime dependency of OpenEXR | BSD-2-Clause (`BSD-2-Clause.txt`) |
| [OpenColorIO](https://github.com/AcademySoftwareFoundation/OpenColorIO) | 2.5.0 | AgX / Filmic / other view transforms | BSD-3-Clause |
| [Manifold](https://github.com/elalish/manifold) | 3.5.2 | Boolean modifier | Apache-2.0 |
| [meshoptimizer](https://meshoptimizer.org) | 1.1 | Decimate modifier | MIT (`MIT.txt`) |
| [Open PGL](http://www.openpgl.org/) | 0.7.1 | path guiding | Apache-2.0 |
| [Jolt Physics](https://github.com/jrouwe/JoltPhysics) | 5.6.0 | Play-mode rigid bodies | MIT |
| [libjpeg-turbo](https://github.com/libjpeg-turbo/libjpeg-turbo/) | 2.1.3 | JPEG decoding | BSD-3-Clause (and the IJG terms in its notices) |
| [libpng](http://www.libpng.org/pub/png/libpng.html) | 1.6.58 | PNG decoding | libpng-2.0 (`libpng-2.0.txt`) |
| [zlib](https://zlib.net) | 1.3.1 | PNG compression | Zlib (`Zlib.txt`) |
| [Zstandard](https://github.com/facebook/zstd) | 1.5.7 | compressed `.scene` files | BSD-3-Clause |
| [DPC++ runtime](https://github.com/intel/llvm) | 7.1.0 | runtime dependency of Embree's build (SYCL) | Apache-2.0 with LLVM exception (`LLVM-exception.txt`) |
| [shaderc](https://github.com/google/shaderc) (with glslang, SPIRV-Tools) | v2025.4 | compiles the GPU path-tracing kernel (GLSL to SPIR-V) at run time | Apache-2.0 (glslang also BSD-3-Clause / MIT parts) |
| [Vulkan-Headers](https://github.com/KhronosGroup/Vulkan-Headers) | 1.4.341 | GPU rendering API declarations (headers only; the Vulkan loader comes with the GPU driver) | Apache-2.0 / MIT |
| [OpenXR SDK](https://github.com/KhronosGroup/OpenXR-SDK-Source) (`OpenXR.Loader` package: the headers and `openxr_loader.dll`) | 1.1.65 | VR View (round 383, ADR 0096): the loader, loaded at run time, reaches the headset's OpenXR runtime | Apache-2.0 OR MIT (`Apache-2.0.txt`, `MIT.txt`) |
| [FFmpeg](https://ffmpeg.org/) (libavcodec, libavformat, libavutil, libswscale, libswresample) | 8.1 | Render Animation's MP4, encoded in-process (task 0077) | LGPL-2.1-or-later (`LGPL-2.1-or-later.txt`); Blender's build enables GPL parts (x264, x265), so as built it is GPL-2.0-or-later (`GPL-2.0-or-later.txt`) |
| [x264](https://www.videolan.org/developers/x264.html) | 35fe20d | H.264 encoding, inside FFmpeg | GPL-2.0-or-later |
| [x265](https://www.videolan.org/developers/x265.html) | 4.1 | H.265 encoding, inside FFmpeg (Linux, macOS) | GPL-2.0-or-later |
| [libaom](https://aomedia.googlesource.com/aom/) | 3.13.1 | AV1, inside FFmpeg (`aom.dll` on Windows) | BSD-2-Clause (and the AOM patent licence) |
| [libvpx](https://github.com/webmproject/libvpx), [Opus](https://opus-codec.org/), [libvorbis / libogg / libtheora](https://xiph.org/) | 1.15.2, 1.3.1, - | codecs inside FFmpeg | BSD-3-Clause |
| [LAME](https://lame.sourceforge.io/) | 3.100 | MP3, inside FFmpeg | LGPL-2.0-or-later |

All of these are permissive, weak-copyleft or GPL-2.0-or-later licenses that are compatible with GPL-3.0. MPL-2.0 (Eigen) only asks that changes to Eigen's own files stay available; Blendity doesn't modify them. A binary build that includes them is therefore also distributed under GPL-3.0-or-later, as Blender's is.

## Shared-project networking (optional in source builds, ADR 0167)

| Component | Version | Use | Notice |
|---|---|---|---|
| [libdatachannel](https://github.com/paullouisageneau/libdatachannel/releases/tag/v0.25.0) | 0.25.0 | WebRTC data channels for shared projects | [MPL-2.0](https://github.com/paullouisageneau/libdatachannel/blob/v0.25.0/LICENSE), bundled under `licenses/libdatachannel/` with the dependencies' notices |

The [transport build guide](../docs/guides/collaboration-transport.md) points to the pinned SDK and source.

## Fetched for developers (optional, round 419, ADR 0112)

A library Blender does not ship as a prebuilt package, fetched only by `packaging/fetch_blender_libs.sh ... --extras`
at a pinned release (its commit checked, `packaging/blender-libs.txt`) into `../blender/extra/<name>`, and compiled
in only when a developer asks (`BLENDITY_TRACY=1`): no default or released build has it.

| Library | Version | Used for | License |
|---|---|---|---|
| [Tracy](https://github.com/wolfpld/tracy) client | 0.11.1 | a developer's frame profiler (`BLENDITY_TRACY=1` builds only; never in a release) | BSD-3-Clause (`tracy-BSD-3-Clause.txt`) |

## What this means for the executables

Apache-2.0 code can be combined with GPL version 3 code, but not with GPL version 2 only. Because Blendity's code is "GPL-2.0 **or later**", the combined program is distributed under **GPL-3.0-or-later** (`GPL-3.0.txt`). This is the same situation as Blender's own binaries, which also bundle Apache-2.0 libraries.

In practice:

- You may use, study, change and share Blendity's source and executables.
- If you distribute a modified executable, you must also offer its source under GPL-3.0-or-later and keep these notices.
- The license texts and notices in this folder must ship with any binary distribution.

The scenes, meshes, textures and renders you make with Blendity are yours. The GPL covers the program, not its output.

## Optional downloads

Not part of any Blendity build; downloaded only when the user asks:

- **AI inbetweening** (tasks 0128-0131, ADR 0046):
  - ONNX Runtime 1.31.0 by Microsoft, MIT (`onnxruntime-MIT.txt`; its third-party notices ship in the download);
  - the inbetweening network, Blendity's own, trained on the CMU Graphics Lab Motion Capture Database
    (mocap.cs.cmu.edu; free to copy, modify and redistribute; "The data used in this project was obtained from
    mocap.cs.cmu.edu. The database was created with funding from NSF EIA-0196217.").
  - The C API's headers are in `extern/onnxruntime/`.

## Ported, not copied

Code re-implemented in Blendity's own functions from a source under another licence keeps that origin's identifier,
copyright holder and notice in its header (ADR 0002, amended by ADR 0104):

| File | From | License of the origin | How it is distributed |
|---|---|---|---|
| `src/render/sky.cpp` (`sky_radiance_internal`, the sky texture's evaluation) | Cycles' `intern/cycles/kernel/svm/sky.h` | Apache-2.0 (`Apache-2.0.txt`; "2011-2022 Blender Foundation", kept word for word in the header, whose SPDX line reads `GPL-2.0-or-later AND Apache-2.0`) | GPL-3.0-or-later through the "or later" clause, like the executables |
| `src/scene/mesh.cpp` (`primitives::quad_sphere`) | Blender's `bmo_create_quadsphere_exec` (`source/blender/bmesh/operators/bmo_primitive.cc`) | GPL-2.0-or-later ("Blender Authors 2023"; named in the function's comment, the file keeps Blendity's SPDX line) | GPL-3.0-or-later through the "or later" clause, like the executables |
| `src/render/panoramic.h`, `src/render/panoramic.cpp` (the five panoramic projections both ways and the cube-face mask) | EEVEE's `eevee_camera_lib.bsl.hh` and `eevee_camera.cc` (`source/blender/draw/engines/eevee/`), adapted there from Cycles' `intern/cycles/kernel/camera/projection.h` | GPL-2.0-or-later ("Blender Authors 2021-2022", kept in both files' SPDX lines with Blendity's own) | GPL-3.0-or-later through the "or later" clause, like the executables |
| `src/scene/pointcloud.h`, `pointcloud.cpp` (the point cloud's types, the splat attributes' meaning and decoding, round 530) | Blender 5.3's `blenkernel/BKE_pointcloud.hh`, `intern/pointcloud.cc`, `makesdna/DNA_pointcloud_types.h`, `io/common/IO_gsplat.hh` | GPL-2.0-or-later ("2023-2026 Blender Authors", kept in the headers) | GPL-3.0-or-later, like the executables |
| `src/editor/weight_paint_automask.cpp` (Weight Paint automasking, task 0519) | Blender's `source/blender/editors/sculpt_paint/mesh/sculpt_automasking.cc` | GPL-2.0-or-later ("2020 Blender Authors", kept in the header with Blender's SPDX line) | GPL-3.0-or-later through the "or later" clause, like the executables |
| `src/scene/mesh_tools_loop.cpp` (`meshops::relax_loops`, `space_loops`, `circularize`, `flatten_loops`, `curve_loops`; round 537) | Blender 5.3's native LoopTools: `source/blender/bmesh/operators/bmo_relax_edge_loops.cc`, `bmo_space_edge_loops_evenly.cc`, `bmo_circularize.cc`, `bmo_curve_edge_loops_between_selected.cc`, `bmo_flatten.cc`, `editors/mesh/editmesh_flatten.cc` | GPL-2.0-or-later ("2026 Blender Authors", kept in the header) | as Blendity's source, GPL-2.0-or-later; in the binaries GPL-3.0-or-later |
| `src/render/gsplat_raster.h`, `gsplat_raster.cpp`, and the splat shaders in `gpu_raster.cpp` (EWA projection of splats, the Gaussian alpha and its cut-offs, the outline threshold, round 532) | Blender 5.3's `draw/intern/shaders/draw_gsplat_lib.bsl.hh`, `draw_gsplat.bsl.hh`, `draw/engines/overlay/shaders/overlay_gsplat.bsl.hh`, `draw/engines/eevee/shaders/eevee_geom_gsplat.bsl.hh` | GPL-2.0-or-later ("2026 Blender Authors", kept in the headers) | GPL-3.0-or-later, like the executables |
| `src/scene/import_splat.cpp` (PLY splat detection and decoding, the SPZ v2-v4 readers, round 531) | Blender 5.3's `io/ply/importer/ply_import.cc`, `ply_import_gsplat.cc`, `io/spz/intern/` | GPL-2.0-or-later ("2026 Blender Authors", kept in the header) | GPL-3.0-or-later, like the executables |
| `src/render/gsplat_math.h` (Gaussian splat intersection, stochastic alpha, SH colour, normal; round 533) | Cycles 5.3's `intern/cycles/kernel/geom/gsplat_intersect.h`, `kernel/geom/gsplat.h`, `scene/pointcloud.cpp` (`update_gsplat_radii`), `util/math_spherical_harmonics.h`, `util/hash.h` (`hash_uint3`, Bob Jenkins' lookup3, public domain) | Apache-2.0 (`Apache-2.0.txt`; "2026 Blender Foundation", kept in the header, whose SPDX line reads `GPL-2.0-or-later AND Apache-2.0`) | GPL-3.0-or-later through the "or later" clause, like the executables |
| `src/editor/paint_automask.cpp` (Weight Paint and Vertex Paint automasking, tasks 0519 and 0525) | Blender's `source/blender/editors/sculpt_paint/mesh/sculpt_automasking.cc` | GPL-2.0-or-later ("2020 Blender Authors", kept in the header with Blender's SPDX line) | GPL-3.0-or-later through the "or later" clause, like the executables |
| `src/render/gsplat_gpu.{h,cpp}`, `src/render/gsplat_gpu_glsl.h` (the card path tracer's Gaussian splats, round 534) | Cycles 5.3's `intern/cycles/kernel/geom/gsplat_intersect.h`, `gsplat.h`, `scene/pointcloud.cpp` (the bounding radius) and `util/hash.h` (`hash_uint3`), through round 533's `gsplat_math.h` | Apache-2.0 (`Apache-2.0.txt`; "2026 Blender Foundation", kept in the headers, whose SPDX line reads `GPL-2.0-or-later AND Apache-2.0`) | GPL-3.0-or-later through the "or later" clause, like the executables |
| `src/render/sky_sun.cpp` (the Sky world's sun as one directional light, round 542) | Blender 5.3's `draw/engines/eevee/shaders/eevee_lightprobe_sphere_bake.bsl.hh` (`sun_extraction`) and `source/blender/nodes/shader/nodes/node_shader_tex_sky.cc` (the sun disc's parameters) | GPL-2.0-or-later ("2019-2026 Blender Authors", kept in the header) | GPL-2.0-or-later, like Blendity's own source |

## Read, not copied

Programs whose formulas, property names or tools Blendity re-implements from reading them or their documentation.
Nothing of their code is in the tree, so no licence text ships; the original's licence is stated for the record, and
`CREDITS.md` names them.

| Program | What Blendity takes | License of the original |
|---|---|---|
| [lilToon](https://github.com/lilxyzw/lilToon) (lilxyzw) | its lighting model's formulas (`lil_common_frag.hlsl`), re-implemented in `src/render/shading.cpp` (ADR 0100), and its material property names | MIT |
| [Poiyomi Toon](https://github.com/poiyomi/PoiyomiToonShader), [UniVRM / MToon](https://github.com/vrm-c/UniVRM), UTS2 | material property names read by the Unity material converter and the texture presets | Poiyomi's own licence; MIT; Unity Companion License |
| [CATS Blender Plugin](https://github.com/absolute-quantum/cats-blender-plugin) | the Avatar window's tools (Fix Model, visemes, decimation, eye tracking, merging), re-implemented | MIT |
| [Cascadeur](https://cascadeur.com/) (Nekki) | the ideas behind physics for animation (ADRs 0042-0045, 0087) | proprietary; ideas only |
| [glTF-Blender-IO](https://github.com/KhronosGroup/glTF-Blender-IO), [SPZ](https://github.com/nianticlabs/spz) (Niantic) | `KHR_gaussian_splatting`'s attribute names, and SPZ version 1's float16 positions, read by `src/scene/import_splat.cpp` (round 531) | Apache-2.0; MIT |
| [OpenMoonRay](https://github.com/dreamworksanimation/openmoonray) (DreamWorks) | an optional external renderer run as a program of its own (ADR 0041, `moonray.yml`); never linked, never shipped | Apache-2.0 |
| [Blender](https://www.blender.org/) (Blender Authors) | what a brush keeps and how pressure drives it, read in `blenkernel/intern/brush.cc`, `editors/sculpt_paint/paint_image_ops_paint.cc` and `paint_stroke.cc` (own size, strength and colour per brush, Unified switches, `hardness * curve(pressure)`, `spacing * (1.5 - curve(pressure))`), written again in `src/editor/brush_slots.cpp` | GPL-2.0-or-later |
| [Blender](https://www.blender.org/) (Blender Authors) | Blender 5.3's animation tools, read in `editors/animation/world_space_copy.cc` (world-space copy and paste: the sampling, the pairing 1 to 1, 1 to many or by name, parents first), `editors/animation/anim_convert.cc` (Convert Rotation: the union of the key frames, continuous Euler), `editors/armature/pose_transform.cc` (Paste Pose's influence and flip) and `editors/transform/transform_mode_align.cc` (Align to Transform Orientation), written again in `src/editor/pose_clipboard.cpp` and `src/scene/animation.cpp` | GPL-2.0-or-later |
| The Live Link bridges (`bridges/`) | Blendity's own code under GPL-2.0-or-later, run inside Blender, Unity, Godot and Unreal as their plug-in terms allow; nothing of Blendity's links into them | - |

## Authorship and copyright

Blendity is copyright Emiliano Manalo and contributors. The source, tests, documentation and books are written with
Anthropic's Claude through Claude Code under a person's direction and review (`docs/AI_DISCLOSURE.md`): the author
approves every task's specification and decision record before code is written, reviews every pull request and merges
it. The model's outputs belong to the user who directed them under Anthropic's terms, and the project licenses them
GPL-2.0-or-later to the extent copyright subsists in them (the human selection, direction, review and editing; a
purely machine-written passage may carry no copyright of its own, and the licence claims none it does not have); the
`Co-Authored-By` trailer on every commit is attribution, not a licence grant. No
third-party code is claimed as the project's own: what is copied is in the tables above with its licence, what is
followed is credited in `CREDITS.md` and the books' References chapter (`docs/Blendity-Architecture.pdf`,
`docs/Blendity-User-Guide.pdf`). The AI is a build-time tool, not a run-time dependency: the program depends on no
service.
