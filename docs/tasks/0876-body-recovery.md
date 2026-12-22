# 0876: Body physics and recovery

- **Status:** in review
- **Authorization:** owner-approved Studio plan through the Hub
- **Requirements:** R-13
- **Decisions:** ADR 0198
- **Implementation:** assigned worker, independent review and joined verification through the Hub
- **PR:** [#548](https://github.com/EmilianoManaloIV/blendity/pull/548)

## Goal
Measure contacts and body recovery without modifying the original clip.

## Scope
Body physics, autophysics and active ragdoll. Exclude inventing movement controllers or changing unrelated authored motion.

## Likely files
- src/scene/body_physics.cpp, autophysics.cpp, ragdoll.cpp and related physics owners
- tests/test_physics.cpp

## Acceptance criteria
1. Check stance, stair contacts, jump, impact and recovery transitions under ADR 0198.
2. Check foot slide, pose, drift and limits. Preserve source clips and exercise Undo and reopen.
3. Existing physics and editor groups and stress cases remain clean.

## Tests and checks to run
- Hub runs filter 0876 then physics, animation and editor groups on Windows and Linux with and without Jolt, full CI per ADR 0134.
- Hub runs editor and physics stress. Keep sanitizer cases separate from timings.

## Risks and edge cases
Jolt availability, contact identity, frame-rate differences and overconstrained targets.

## Documentation to update
- ADR 0198, changelog fragment per ADR 0123, evidence in this spec. Hub owns decision index.

## Evidence and fixture limits

- tests/test_physics.cpp 0876 uses a two-box weighted body and an unweighted pre-bent pair of 0.75 m leg bones. src/scene/ik.cpp solves a two-bone chain analytically. A rigid single link cannot reach a fixed contact at a changing distance. Both the actual shin tip and the foot target must stay planted on frames 0-5 and 25-30 after a native clip round trip.
- The second landing rises 18 cm. This is a step between authored contacts, not a locomotion controller. With no contact between frames 6 and 24, the ballistic midpoint should be 0.5 g (0.3 s)^2 above the average endpoint height. See src/scene/body_physics.cpp autophysics_prepare and autophysics_finish, and src/scene/autophysics.cpp solve_centroidal.
- The Jolt fixture compares an unperturbed 15-degree target with motors released on frame 10, an impulse of 20 N s on Upper and motor recovery from frame 14. On the reopened clip, the Y-axis swing and twist checks use the ordinary joint limits of 60 and 40 degrees in src/scene/ragdoll.cpp limits_for. Compare final tip movement and residual against the baseline after 90 frames at 30 Hz.
- The autophysics editor fixture checks exact serialized source bytes at ghost display and after one Undo. The existing ragdoll editor fixture covers event controls, simulation, Apply and Undo.

## Outcome
Independent static review approved the revised leg in 0bcf0ec7. Run the two 0876 cases and both editor cases cited above. This isolated integration carries only body tests and documentation. Windows diagnostic build 85ab9adf passed 436 checks with Jolt. Peak horizontal slide measured 0.000006 m on level ground and 0.000007 m on the 18 cm step. The reopened impact case peaked at 0.086291 m displacement and ended at 0.000216 m residual. Separate editor controls remain pending.
