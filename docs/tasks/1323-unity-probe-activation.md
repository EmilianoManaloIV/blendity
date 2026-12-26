# 1323: Verify the active Unity bake probe scene

- **Status:** in review
- **Authorization:** Hub assignment for owner-approved 1.2.5 #555 qualification on 727fe12ad
- **Requirements:** Q-03 regression testing for round 1131
- **Decisions:** none needed for a harness correction
- **Implementation:** assigned probe1323 worker
- **PR:** [#555](https://github.com/EmilianoManaloIV/blendity/pull/555) pending Hub integration

## Goal
Allow the eligibility fixture to run when Unity has already activated the additive scene. Refuse to create probe content in any other scene.

## Scope
- In scope are the activation guard and offline regression checks.
- Receiver code, profile policy, private captures and live launches are outside this round.

## Likely files
- `tools/ll125/bake_check/BakeProbe1131.cs` and adjacent harness tests.

## Acceptance criteria
1. When the additive scene is already active, skip the setter and proceed.
2. Otherwise request activation once and check actual scene identity again. Proceed on a match even if the setter returned false. Throw "Cannot activate probe" before object creation on mismatch even if it returned true.
3. Preserve scratch guards, non-static exclusion, static inclusion, original scene restoration, additive close, profile checks and output.

## Tests and checks to run
- Exercise the guard offline with simulated scene state, run bake_check unit discovery and compare against the scratch retry.
- No geometry or product changes require stress. Hub owns joined and live checks.

## Risks and edge cases
A setter result alone can reject a valid scene or mask a mismatch. Keep activation inside the cleanup region.

## Documentation to update
- `changelog.d/1323-unity-probe-activation.md` only. No user-facing change.

## Outcome
On base 727fe12ad, the guard matches the three successful round 1131 scratch retry probes after newline normalization. Each prior exact run logged "Cannot activate probe". The retry logs passed both static controls, retained Built-in and URP legacy import and reported HDRP color refusal. Evidence is in the private round 1131 Unity profile folders under `exact-failed.log`, `probe.log` and `project/Assets/Editor/BakeProbe1131.cs`.

- `tools/ll125/bake_check/unity_api.ps1` passed in-memory diagnostics against 2022.3.22f1 and 6000.6.7f1.
- `check.py <capture> --preflight all` accepted all eleven existing profile logs. This is offline evidence only.
- Independent test engineer reproduced the already-active failure on 727fe12ad. All 16 tests passed with `py -3 -B -m unittest discover -s tools/ll125/bake_check`, including five simulated scene cases in `test_activation.py` using PowerShell Add-Type. Independent reviewer approved tree `a96b5efea0fb48c6842426b6387395beb7fd64b1` with no findings before this review receipt was added. Hub retains fresh joined profile runs, CI and publication.
