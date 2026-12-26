# 1326: Unity offline API diagnostics

- **Status:** in review
- **Authorization:** owner-approved 1.2.5 plan, Hub assignment 1326 on 786c8b7e3 for #555
- **Requirements:** Q-03 (tests)
- **Decisions:** none needed
- **Implementation:** 1326 diagnostic worker
- **PR:** [#555](https://github.com/EmilianoManaloIV/blendity/pull/555) via Hub

## Goal
Compile the same object identity API branch as Unity. The 6000.6 diagnostic currently reports
CS0619 for GetInstanceID after all 32 import policy cases pass.

## Scope
- In scope are offline compiler symbols and focused Windows CPU tests.
- Product code, live acceptance, installations and publication stay outside this round.

## Likely files
- `tools/ll125/tests/{1095/check.ps1,1096/check.ps1,1098/api.ps1}`
- Shared version probe and regression script under `tools/ll125/tests/`.

## Acceptance criteria
1. Preserve the 2022 and pre-6000.5 paths. Add UNITY_6000_5_OR_NEWER from minor 5 onwards in 6000, including double-digit minors.
2. All three diagnostics pass against installed 2022.3.22f1 and 6000.6.7f1 references.
3. Preserve policy-only operation, export rollback and retry checks, and failure on compiler errors.

## Tests and checks to run
- PowerShell 7 regression for version boundaries and both installed reference sets. Check policy-only and a negative compiler control.
- Check fragment and diff. No geometry stress or native builds for this script-only fix. Hub owns joined checks.

## Risks and edge cases
String comparisons can misclassify minor 10. Editor and Data paths differ, and 1098 uses a bare version.

## Documentation to update
- `changelog.d/1326-unity-api-diagnostics.md`

## Outcome
PowerShell 7 unity_api_regression.ps1 passed all four version cases and both reference sets across all three scripts. 1096 reported five CS0618 warnings on Unity 6. A temporary #error in the 1095 fixture produced CS1029 and exit 1. Independent testing passed the same matrix and 18 additional version/path cases. Omitting CoreModule in memory caused 1095 to reject the compilation. Independent review approved with no findings. Hub owns joined verification and CI.
