# 1102: Unreal light and probe conversion

- **Status:** in review
- **Authorization:** owner-approved 1.2.5 plan, Hub dispatch 1102 at 439a18a3
- **Requirements:** R-05 physical lights and R-11 mobility and probe configuration. Preserve R-06 interchange and R-10 camera processing. Q-03 tests, Q-04 and Q-06 bounded updates, Q-05 preserve local work.
- **Decisions:** ADR 0214 radiometry from 1066, 0086 discovery unchanged, 0123 fragments, 0134 checks
- **Implementation:** Unreal receiver worker
- **PR:** Hub integration

## Goal
Transfer calibrated lights and reflection volumes into an isolated Unreal preview with explicit fidelity limits.

## Scope
Convert 1066 conventions using 1079 data and 1099 dispatch. Handle environment orientation, atmosphere, shadows, area dimensions and mobility. Exclude asset import, editor settings, bake or capture execution and changes to authored actors.

## Likely files
- bridges/unreal/BlendityLiveLink/Source/BlendityLiveLink/Private/LinkLighting.cpp
- tools/ll125/tests/1102/

## Acceptance criteria
1. A 100 cd axial spot gives reference 100 and 25 lux at 1 and 2 m. Full 20/40 degree cones become 10/20 half angles. A rotated sun follows the converted forward axis.
2. Preserve legacy dispatch and local overrides. Report unsupported shapes or stale samples without applying corrupt data.
3. Repeated configuration is stable and never claims baked probe data. No regressions in joined checks.

## Tests and checks to run
Exercise calibrated, rejected and replay fixtures with small CPU checks. Hub runs Unreal automation, saved room replay, measured illumination, independent verification, affected suites and responsiveness stress.

## Risks and edge cases
Unreal mobility constraints on attached previews, cone clamping, area approximation, atmosphere conflicts and missing cubemaps require visible limits.

## Documentation to update
changelog.d/1102-unreal-light-and-probe-conversion.md

## Outcome
Implemented lights=1 against the 1071 envelope and 1079 body through the 1099 feature callback. Legacy actors are hidden while their transient replacement is active. Existing native actors stay outside the managed set. A BlendityLocalOverride actor tag blocks linked updates. Arrays above 128 and unsupported discs reject the owner update. Reflection boxes require native recapture. A captured sky with the requested angle recorded substitutes for an unresolved HDRI. The native atmosphere needs a directional light.

Independent CPU testing found stale probe ordering, warning aggregation, cleanup protection and sun reassignment issues. Review found duplicate legacy fallback after a rejected class change and unnecessary sun scans. Corrected these and added paired legacy replay and deletion coverage. Independent re-review passed by inspection.

Run py -3 tools/ll125/tests/1102/replay.py for the five-message fixture. Bind the isolated receiver to unreal-a, room, s1 and object 42. Measure on-axis at UE (400,100,200) and (500,100,200) cm after revision 1. Verify the rejected disc retains the spot, revision 3 faces +Y, stale revision 1 does nothing and revision 4 retires the preview. Pass a JSON object with lux_1m, lux_2m, sun_forward and remaining to --measurements. The 2 percent tolerance is a fixture choice. Synthetic readings passed one positive and three negative checks. No renderer measurements yet.

Hub must run Blendity.LiveLink.Lighting.Conversion, joined package builds, authored-scene replay, disconnect, reopen and stress checks. Confirm sender retirement when a probe component disappears while its owner survives. No imported probe pixels, HDRI asset resolution, native bake or renderer parity claimed.
Joined protocol update 1071 v4 requires lights=1 and probes=1. Test matching placement revisions, separate reflection and irradiance retirement, stale retirement and preservation of authored boxes in the same Unreal automation.
