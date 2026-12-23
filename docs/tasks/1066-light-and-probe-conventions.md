# 1066: Light and probe conventions

- **Status:** in review (approved for dispatch)
- **Authorization:** Owner-approved 1.2.5 plan, Hub brief 1066, base 439a18a3.
- **Requirements:** R-05, R-11, Q-03 through Q-06. R-06 file IO and R-10 filters remain unchanged.
- **Decisions:** ADR 0214, building on 0050, 0055, 0116 and 0183.
- **Implementation:** contract owner
- **PR:** Hub integration pending

## Goal
Give senders and receivers a reproducible world-space light reference and distinguish probe placement from captured data.

## Scope
In scope are constant-work CPU validation, explicit unit assumptions and ideal axial illuminance.
Sender encoding, persistence, native rendering, recapture, edits and peer negotiation belong to consumers.

## Likely files
- src/scene/ll125/ll125_radiometry.{h,cpp}
- tests/ll125/test_1066.cpp

## Acceptance criteria
1. A +Z spot at (1,2,3) of 100 cd gives 100 and 25 lux on perpendicular targets (1,2,4) and (1,2,5).
   Check rotated axes, isotropic flux and directional lux. Reject invalid frames and singular distances.
2. Refuse unknown units until a compatible assumption is recorded. Validate full cones, one-sided area
   dimensions, finite linear colour, optional Kelvin, shadows, mode and range. Never give point lux for panels.
3. Separate configuration from revision-matched irradiance or reflection samples. Reject stale, missing
   and mismatched evidence. A corrected retry succeeds without mutating the prior input.

## Tests and checks to run
Independent CPU tests and review, then Hub joined Windows/Linux/macOS discovery and Live Link regression.
No mesh stress or undo path changes. Confirm constant work without allocation or jobs.

## Risks and edge cases
Legacy scene intensity has no physical tag. Prevent double tint, wrong cone halves and false capture claims.

## Documentation to update
ADR 0214 and changelog.d/1066-light-and-probe-conventions.md.

## Outcome
Implemented the v1 contract on 439a18a3. Independent test engineer added five cases in
tests/ll125/test_1066.cpp. PowerShell fixture arithmetic confirmed +Z targets and 100/25 lux
and 100 lm at 2 m gives 1.989436789 lux. py tools/dev/changelog.py check passed.
Hub to run blendity_tests --group ll125_1066 and joined platform and receiver checks.
Review and exact candidate evidence tracked in the Hub return for 1066.
