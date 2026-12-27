# 1440 Defer Unity lightmap cleanup across scene replacement

- **Status:** in review
- **Authorization:** Hub 1440, confirmed 1413 crash on 901fa9a1
- **Requirements:** preserve 0836 and 1278 lightmap ownership, additive reopen and native lighting
- **Decisions:** no new dependency
- **Implementation:** unity1440
- **PR:** Hub integration pending

## Goal
Avoid the fatal LightmapSettings manager access inside NewScene during transfer case changes. See D:/blab/rooms126/check901f-private/trial/unity.log:5293–5301.

## Scope
Only Unity lightmap callback lifecycle, relevant tests and fragment. Preserve transport, page validation, native bake ownership and the existing replay inventory.

## Likely files
bridges/unity/com.blendity.livelink/Editor/LiveLinkLightmaps.cs and Tests/Editor/ReplayTests.cs, focused CPU controls.

## Acceptance criteria
1. No lighting API or renderer traversal from close, activation, new or open callbacks. Coalesce work onto a later editor pass with valid loaded active scene and no active bake. Never access lighting during teardown.
2. Single new/open invalidates old ownership and stale restores. Additive close and immediate reopen trim only unreferenced matching owned trailing pages, repair mode only for fully owned color atlas, then restore valid saved bindings.
3. Preserve native data, directional/masked and user pages, terrain and renderer references and running bake. Use one guard for deferred ClearPage cleanup too.
4. Replay waits for deferred restoration before checking HDR, retains directional negative. Exercise rapid replacement, repeated callbacks and blocked cleanup via focused controls.

## Tests and checks to run
Isolated Unity-reference compilation for 2022 and 6000, focused CPU lifecycle controls, Unity offline gate, diff and fragment checks. Hub runs 1413 and editor regressions. No native launch here.

## Risks and edge cases
Unity can lack the global manager during synchronous replacement. Scene handles can become invalid before a deferred pass. Do not scan all scenes on each update. Keep work proportional to queued changes.

## Documentation to update
1440 fragment and Hub report with fresh native rerun instructions.

## Outcome
The 25 simulated lifecycle checks, 8 transfer controls and 7 Unity gate checks passed. Offline runtime, editor and test assemblies compiled on both reference sets and the injected Checker1413 compiled with Unity 2022.3 references. Native transfer, HDR reopen and mixed lighting checks remain with Hub.
