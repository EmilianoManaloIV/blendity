# 0711: Reuse the left split prefix in LightTree builds

- **Status:** in review
- **Authorization:** Standing owner approval for in-goal task specs above the weekly reserve.
- **Requirements:** R-03, R-05, Q-04, Q-07
- **Decisions:** Preserve ADR 0121 and its deterministic spatial and orientation-aware split. This changes only repeated accumulation of the same ordered operands.
- **Implementation:** Separate implementer, independent test engineer and reviewer. The Hub owns compilation, timing, stack integration and publication.
- **PR:** [Review branch against main](https://github.com/EmilianoManaloIV/blendity/compare/main...task%2F0711-light-tree-prefix).

## Goal

Reduce the CPU light-tree rebuild time observed during a real rendered Camera Preview rig drag while preserving identical tree, emitter choice and rendered output.

## Scope

- In: Reuse the cumulative left prefix as the eligible split advances across buckets. Reset it at the start of each eligible axis, advance exactly once before testing each cut, and keep right-side accumulation in its original order.
- Out: Reordering cone merges, changing the bucket count or split criteria, tree layout, branch choice, cache or camera behavior. Rebuilding independently changing branches, approximating sampling and reducing image quality belong to other work.

## Likely files

- `src/render/light_tree.cpp` at `best_split`.
- Scratch exact vector and build benchmark entries. Reuse the current lighting tests and real rendered Camera Preview fixtures.
- The task, measurements and a performance changelog fragment if retained.

## Acceptance criteria

1. Keep each left prefix's original ascending operand sequence and every right suffix's original fresh ascending sequence. Advance the prefix even for an invalid split. Preserve the existing strict threshold tie, split and fallback rules.
2. Compare the entire flat 16-word node buffer, leaf map, cached and uncached selected emitters, and forward and reverse probability bits within each GCC and MSVC release flavor. Use frozen scalar input bits and cover tied thresholds, empty buckets, mixed one- and two-sided emitters, degenerate positions and branch-boundary samples. Keep exact data and separate timed runs.
3. Show that the accepted real Rendered drag still produces exact outputs at matched sample ordinals, with the same lighting, geometry keys and mesh-light behavior. Keep F12, Bake and cached-tree controls exact.
4. Run mirrored, resource-matched timing for the direct rebuild and real Rendered drag. Require a repeatable benefit outside stock drift and confirm that the real tree remains rebuilt for the same observed motion. Report full drag, rebuild, cache and memory separately.

## Tests and checks to run

- Run focused LightTree tests, lighting/render/editor groups and applicable exact F12, Bake and Camera checks. Verify ordinary app, tests and stress closure under ADR 0134.
- Compare raw fixed-state inputs and results in both Linux and Windows Release configurations. Run a split threshold tie where moving past empty buckets must retain the original first selected cut.

## Risks and edge cases

- Cone union and floating-point addition depend on operand order. Reverse or cached suffix construction risks different results.
- Flat buffer index fields use integer bit patterns stored in float words. Compare exact bytes and serialize explicit fields to avoid object padding.
- The 55 fewer structural calls per eligible axis include empty-bucket additions. Native tests determine the actual elapsed benefit.
- The default render pulse also includes separately measured sampling and Scene rendering costs.

## Documentation to update

- Store paired direct and actual Rendered drag measurements here and in a scoped performance report. If retained, add `changelog.d/0711-light-tree-left-prefix.md`.

## Outcome

The accepted nested camera probe measured 689.22 ms of LightTree reconstruction across all seven real steady moves, within a 713.76 ms build envelope. Each rebuild used 14,988 emitters and 29,975 tree nodes. The separate stock source proof checked all 45,056 occupancy and cut states. A left-only cumulative fold changes the structural Bucket additions from 132 to 77 per eligible axis while preserving the operand sequence. Product and timing evidence follow. [Actual nested trace](D:/Blendity-agent-scratch/0666/camera-preview-531/nested-build-0704-v1/run-nested-a/nested-build.json) · [Exact source-order proof](D:/Blendity-agent-scratch/0666/camera-preview-531/light-tree-prefix-proof/summary.json)

Both native Windows Release flavors passed the eight direct exact cases, including the 14,988- and 100,000-emitter files. The flat node buffer, leaf map, cached and uncached choices, and forward and reverse probability bits match within each flavor. This verifies the compiled native output for those inputs. The actual Camera Preview capture and paired performance measurements remain separate. [Dependency-free receipt](D:/Blendity-agent-scratch/0711-native-exact/run-r1/dep/exact.json) · [Optional-library receipt](D:/Blendity-agent-scratch/0711-native-exact/run-r1/opt/exact.json)

The GCC Release links reproduced the three original stock products and built the corresponding candidates by replacing only the LightTree object. The independent Linux direct test passed the same eight cases with exact flat nodes, bounds and cones, leaves, sample choices and reverse probability data. The paired real Camera capture used these Release object inputs. [GCC exact receipt](D:/Blendity-agent-scratch/0711-light-tree-direct-linux/exact-a/receipt.json)

The fixed-sample rendered Camera Preview check passed against the accepted #531 stock reference. All 22 visible checkpoints and all eight drag-move sample ordinals match, including the source camera and IK pose, the settled composite, linear HDR, depth, IDs and raw color. The capture uses the original stock fixture objects with only LightTree replaced. It ran in a clean two-core, 8 GiB, zero-swap window. This qualifies the exact visual route before measuring elapsed improvements. [Matched Camera output](D:/Blendity-agent-scratch/0711-light-tree-camera/run-exact-a/parity.json)

The first clean direct paired timing block used the same verified GCC binaries and frozen inputs. On the synthetic 14,988-emitter case, all four paired medians fell from 105.81–107.63 ms to 83.82–84.30 ms, a 20.8–21.8% reduction. The gains were 21.99–23.44 ms against at most 1.39 ms mirrored stock drift. On the separate 100,000-emitter stress input, all four gains exceeded stock drift, with a wider 48.72–167.14 ms range. These are ordinary builder timings on synthetic geometry. The real drag timing below measures the gain on the exact Camera route separately. [Direct rebuild clocks](D:/Blendity-agent-scratch/0711-light-tree-direct-linux/clock-direct-a/receipt.json)

The first verified real-drag window saved 154.23 ms of LightTree rebuild time across the seven steady moves (662.03 to 507.80 ms), and 172.14 ms in total frame-body time (2,557.55 to 2,385.41 ms). The three stock bookends varied by 15.20 and 41.00 ms respectively. The candidate still missed all seven 144 FPS deadlines. The independent reverse order below checked repeatability. The original timing parser rejected raw cache-key numbers across isolated processes. Those numbers incorporate material pointers. The successor preserved the lookup and change pattern across all 20 draws and revalidated original ray, geometry, motion, sample, binary and environment evidence. [Forward receipt](D:/Blendity-agent-scratch/0711-camera-timing-v2/f1/forward-recovery.json)

The reverse window revalidated the same fixed fixture, rays, cache transition pattern and seven LightTree rebuilds. Both timing orders exceeded matched stock spread for all four scopes. Frame-body savings were 172.14 ms forward and 133.04 ms reverse across seven steady moves (6.7% and 5.2%). Rebuild savings were 154.23 and 136.61 ms. All seven moves still missed the 144 FPS deadline in each arm. The separate functional and release results follow. [Mirrored result](D:/Blendity-agent-scratch/0711-camera-timing-v2/combined-f1-r1.json) · [Performance report](../perf/0711-light-tree-prefix.md#mirrored-rendered-camera-preview-timing)

The ordinary Linux app F12 and Generate Lighting replay passed in a clean Release functional service. Decoded 96 × 72 PNG display pixels, decoded saved RGBE pixels and all exported Bake pages matched stock in both tested modes. Zeroing emission changed all 16 sampled receiver pixels in each F12 arm. Turning the Bake light tree off changed 3,210 irradiance texels in each arm while preserving the layout. Public F12 used the default-enabled tree. The original eight app invocations produced matching exports and stopped at receipt serialization. A corrected variable name and checksum-manifest formatting allowed a fresh run to complete. [Functional receipt](D:/Blendity-agent-scratch/0711-light-tree-functional-v2/run-a/verified.json) · [Fixture scope](D:/Blendity-agent-scratch/0711-light-tree-functional-v2/RUN.md)

Both ordinary Windows Release configurations linked their app, tests, and stress targets with the accepted MSVC 14.51.36231 tools. Independent Linux log comparison matched all 995 ordered cases and their clean totals in both arms: 9,951 lighting, 40,721 render and 4,440 editor checks. The completed Linux stress result appears below. Windows groups are checked independently. [Linux group comparison](D:/Blendity-agent-scratch/0711-light-tree-linux/suites-a/groups-independently-verified.json) · [Dependency-free Windows links](D:/Blendity-agent-scratch/0711-native-release/build-a/dep/build.json) · [Optional Windows links](D:/Blendity-agent-scratch/0711-native-release/build-a/opt/build.json)

The ordinary Linux suite finished successfully on both stock and candidate. Its completed responsiveness report listed the same 37 operations in order, with the same six budget overruns in both arms. Quick editor rendering and responsiveness completed with two guest cores, a 2.65 GiB measured peak and zero swap. Those stress rows are functional observations alongside concurrent work. The isolated Camera benchmark supplies the elapsed improvement. [Completed Linux suite](D:/Blendity-agent-scratch/0711-light-tree-linux/suites-a/summary.json)

Dependency-free Windows passed the three unfiltered groups on the same sealed test executable: 9,949 lighting, 40,706 render, and 4,440 editor checks. The first editor replay lacked the repository documentation fixtures. The corrected run staged all 18 archive files, passed both document tests and finished with zero failures. The recovery summary used a fixture path as its final job key. Independent reconciliation verified the actual invocation, executable and log hashes and recorded the group from its process receipt. [Dependency-free groups](D:/Blendity-agent-scratch/0711-native-release/dep-groups-verified.json)

The optional-library Windows build also passed the three unfiltered groups on its sealed executable: 10,005 lighting, 40,827 render and 4,466 editor checks. Its first editor run reported the same two missing-document failures. The fresh archive-backed replay verified both named cases and zero failures. All local Release gates in this task passed. The new review head still requires GitHub CI. [Optional-library groups](D:/Blendity-agent-scratch/0711-native-release/opt-groups-verified.json)
