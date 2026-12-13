# 0660: Stagger the periodic skin-key verification

- **Status:** in review
- **Authorization:** The owner approved task 0660 in the Hub after the focused SideRail comparison.
- **Requirements:** R-13, Q-07
- **Decisions:** ADR 0124 (pose and binding cache)
- **Implementation:** Implementer, test-engineer, and code-reviewer roles coordinated by the Hub.
- **PR:** Pending.

## Goal

Keep periodic skin-cache verification from concentrating several expensive weight scans in the same posing frame. Preserve fallback detection of edits that bypass the normal scene and mesh version checks.

## Scope

- In: The phase of existing periodic skin-key checks and their regression coverage.
- Out: Changing the check interval, removing weight or bone checks, changing skinning geometry or physics timing, and editing owner fixtures.

## Likely files

- `src/scene/skin.cpp`, `SkinModifier::modifier_dependency_hash` and the runtime-only `SkinKeep`.
- `tests/test_animation.cpp`, round 469 skin-key verification tests.
- `changelog.d/0660-stagger-skin-key-verification.md` for the measured effect and the cache behavior.

## Acceptance criteria

1. Concurrently exercised skins receive different initial check phases. Each continues to check at least every 64 kept requests after initialization, and the explicit verify mode continues checking on every kept request.
2. Supported mesh and bone edits invalidate the key immediately. An unversioned bone rename is still detected and repaired within 64 kept requests. Pose output and skin-binding reuse agree with the control.
3. Measure both IK and FK on scratch copies of Shinano and Shinano within SideRail on the current Vulkan stack. Record total intervals over 16.67 ms, maximum interval, correctness, and one spring step per movement. Record whether the periodic FK spikes disappear and whether any other spikes remain.

## Tests and checks to run

- Focused round 469 animation cases, then animation and editor groups in the normal Windows configurations and under Linux.
- Separate locked comparison on the two authorized scratch fixtures, with full physics and card presentation.

## Risks and edge cases

- A check-phase seed must stay runtime-only and must be safe when skin-key lookups use multiple threads. Distinct skins may still collide in busy scenes or when their requests progress at different rates.
- Upper-bound and full verification tests must still prove recovery when edit epochs are bypassed.

## Documentation to update

- The task outcome, performance and architecture fragment sections under ADR 0123, and linked ADR 0124 if the original interval wording needs clarification.

## Outcome

Existing SideRail FK scratch runs recorded 11 recurring prebuild misses, 16 movements apart. Every one spent 9.28 to 10.44 ms hashing skin keys, compared with a normal median of about 0.09 ms. The current implementation forces a fresh pose walk and scans vertex-group weights after every 64 kept requests. The independent test engineer traced this as the likely cause and identified the existing direct-rename recovery test. A six-run comparison on the reviewed 0659 Vulkan build isolated the check schedule. The stock schedule missed 12 of 120 SideRail FK deadlines and peaked at 24.01 ms. Spreading the existing scans across requests missed 1 of 120 and peaked at 17.05 ms. A diagnostic bypass of periodic membership scans reached 0 of 120 and a 14.11 ms maximum, but it reduces detection of unversioned weight membership edits. This task preserves the existing scans and tests the phase change across all four fixture and gesture combinations. Each comparison frame stepped 57 spring chains once. See the [scratch comparison](D:/Blendity-agent-scratch/0657/0659-skin-diagnostic-results/report.txt).

A second alternating comparison covered both fixtures and gestures. It cleared all 120 deadlines per gesture for Shinano and all 120 SideRail FK deadlines with staggering. SideRail IK missed 6/120 with staggering, down from 10/120, and worst cadence fell from 21.77 to 18.19 ms. Mean SideRail IK work rose from 11.26 to 12.34 ms. The production check must reproduce the tail improvement and identify the remaining SideRail IK cost. See the [four-case scratch comparison](D:/Blendity-agent-scratch/0657/0660-stagger-matrix/report.txt).

The reviewer approved the code and tests. The C++ check phases are assigned under the existing skin mutex. The first check is due within 1–64 kept requests, and it repeats every 64. The distribution tests exercised 12 dense skins, including unversioned rename recovery and normal versioned weight editing.

The Windows release with Blender libraries passed 5,212 animation checks and 4,485 editor checks. Dependency-free Windows passed 5,208 animation and 4,470 editor checks. Dependency-free Linux passed 5,212 animation and 4,448 editor checks. In each configuration a separate run with explicit every-request verification passed 17 checks. App and test binaries built on both platforms. The required audits, including documentation citations and coverage, passed.

The production comparison alternated the reviewed Vulkan baseline and task 0660 in 16 runs of 60 movements at a 120 fps cap. All 960 movements accepted a card presentation and stepped 57 spring chains once. The locked timing run recorded zero competing build or test processes.

| Fixture and gesture | Intervals over 16.67 ms | Worst interval |
|---|---:|---:|
| Shinano IK | 0/120 → 1/120 | 14.76 → 16.96 ms |
| Shinano FK | 4/120 → 0/120 | 20.08 → 14.10 ms |
| SideRail IK | 7/120 → 1/120 | 23.67 → 16.82 ms |
| SideRail FK | 7/120 → 0/120 | 19.79 → 14.34 ms |

Over all four cases, misses fell from 18/480 to 2/480. The 60 fps goal stays open for both IK fixtures. The [per-frame production report](D:/Blendity-agent-scratch/0657/0660-production-timing/report.txt) names each miss and keeps the first move timing separate.

References live in `src/scene/skin.cpp` (pose and key refresh), `tests/test_animation.cpp` (round 469 direct bone rename), and the Hub scratch gather-tail trace.
