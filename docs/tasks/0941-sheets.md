# 0941: Thin surface collision

- **Status:** in review
- **Authorization:** Owner approved the 1.2.3 Auto Colliders plan on 2026-12-21, row 0941.
- **Requirements:** R-01, R-02, R-03, R-08
- **Decisions:** ADR 0196 and shared contract 0932
- **Implementation:** Geometry task owner
- **PR:** Hub integration pending

## Goal
Give an open wall, fence or floor collision thickness on a chosen side without editing its render geometry.

## Scope
- In scope are immutable evaluated open faces, local metre thickness, winding-relative side, protected volume checks and diagnostics.
- Orchestration, opening discovery, UI, refit and registration belong to other rows.

## Likely files
| Owner | Paths |
| --- | --- |
| 0941 | src/scene/ac123/sheets.h and sheets.cpp, tests/ac123/test_sheets.cpp, this spec and changelog.d/0941-sheets.md |

## Acceptance criteria
1. Positive, negative and centered fits produce outward convex prisms of the requested depth. Reversing winding exchanges sides. Input stays unchanged.
2. Refuse nonmanifold edges and disconnected vertex fans with a warning. Reject invalid, closed, ambiguous or over-budget input without partial output.
3. A protected opening intersecting any extrusion stops the fit. Separated fence panels leave their gap clear.
4. Cancellation produces no applicable compound. Existing suites and stress show no regression.

## Tests and checks to run
- Independent fixture checks and diff checks here. Hub runs ac123 sheets, physics and editor on Windows and Linux, full CI including sanitizers, and editor geometry stress comparing overlap and problem counts.

## Risks and edge cases
Conservative bounds can refuse tangency or diagonal gaps. Require planar convex faces with at most 32 corners, zero padding and explicit thickness. Split concavities upstream. Adjacent bent panels can overlap or leave seams and need downstream fit diagnostics.

## Documentation to update
- changelog.d/0941-sheets.md

## Outcome
Implemented the detached sheet fitter and ten independently authored native fixtures. Review identified capsule endpoint rounding at large coordinates. Bounds now use double precision and an eleventh fixture covers tangency and separation. Review also prompted cancellation checks during topology and copying, a final check before readiness and face and position diagnostics on opening conflicts. A twelfth case covers float rotation uncertainty for a long narrow protected box. Script checks covered reciprocal edges and outward normals for 180 prism cases and compared 21,699 vertex links against a connectivity oracle. These checks model the formulas only. See the Hub return for review evidence. Native fixtures, platform suites, stress and CI remain pending Hub integration.
