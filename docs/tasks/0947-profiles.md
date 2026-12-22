# 0947: Choose and customize Auto Collider profiles

- **Status:** in review
- **Authorization:** Owner approved the 1.2.3 plan on 2026-12-21, Hub task 0947.
- **Requirements:** R-01, R-02, R-03, R-08
- **Decisions:** ADR 0196 and the 0932 model contract
- **Implementation:** Assigned worker with independent testing and review
- **PR:** Hub integration pending

## Goal
Choose a fitting budget for a particular object and see how changed values affect accuracy and cost before preview.

## Scope
- Supply Architecture, Furniture, Stairs, Terrain, Props, VRChat Quest, High Accuracy and Moving Objects defaults, editable settings, summaries and a versioned persistence record.
- Fitting and cache integration belong to 0958. Editor selection and storage belong to the integrating caller. No device performance guarantee or change to safety checks.

## Likely files
- src/scene/ac123/profiles.h and profiles.cpp
- tests/ac123/test_profiles.cpp

## Acceptance criteria
1. Eight named profiles have distinct valid settings. Quest favors fewer parts, High Accuracy tightens both error bounds and Moving Objects requests moving compatibility.
2. Summaries show actual limits, padding, separate missed and excess bounds in metres, moving mode, changes from defaults and the cost tradeoff.
3. Each default and customized selection round-trips exactly with stable identity. Reject unknown versions, malformed or trailing data and out-of-range fields without changing the destination.
4. Respect 1 to 64 parts, padding 0 to 1 m and finite nonnegative errors up to the model length ceiling.

## Tests and checks to run
- Isolated profile checks and fragment validation. Hub runs the registered profiles and editor groups on Windows and Linux, then CI and joined save/reopen checks. No geometry algorithm changes.

## Risks and edge cases
Locale, signed zero, corrupt saves and stale cache entries. A profile never relaxes protected space or overrides a body safety requirement.

## Documentation to update
- changelog.d/0947-profiles.md and profile usage here.

## Choosing a profile

The part limit caps the number of shapes. Missed distance bounds how far the source may extend outside collision. Excess distance bounds how far collision may extend beyond the source. Tighter limits can require more shapes and more physics work. If no safe fit meets the budget, increase the part limit or split the object. Keep required openings protected independently of the error limits.

| Profile | Parts | Missed (m) | Excess (m) | Intended use |
|---|---:|---:|---:|---|
| Architecture | 32 | 0.02 | 0.01 | Rooms and doorways |
| Furniture | 16 | 0.025 | 0.015 | Separate seats and legs |
| Stairs | 48 | 0.005 | 0.005 | Preserve small tread changes |
| Terrain | 64 | 0.05 | 0.03 | Cover broad surfaces |
| Props | 8 | 0.03 | 0.02 | Small static objects |
| VRChat Quest | 4 | 0.05 | 0.03 | Reduce shape count, verify on device |
| High Accuracy | 64 | 0.001 | 0.001 | Allow more shapes for fine detail |
| Moving Objects | 12 | 0.015 | 0.01 | Request moving-compatible shapes |

All start with zero padding. Only Moving Objects enables moving compatibility by default. Actual body requirements still apply. For example, changing Props to 12 parts keeps the Props identity and both error limits. The summary shows the previous limit of 8. Save the full encoded record in the compound options and advance the fit request after each change.

## Outcome
The independent tester supplied selection, override, round-trip and malformed-input cases. Review identified a Windows fast-math risk in finite checks. The implementation now uses the core bit predicates. C++17 syntax, contract inclusion, documented defaults and fragment checks passed. See the Hub return for final review and revision. Native execution, editor save/reopen and CI remain pending.
