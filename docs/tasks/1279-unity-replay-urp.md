# 1279: Activate URP for the Unity replay

- **Status:** in review
- **Authorization:** Approved 1.2.6 Unity receiver and compatibility checks, Hub assignment 1279
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** Exercise the installed pipeline in an isolated world fixture.
- **Implementation:** Hub Unity replay worker
- **PR:** Pending

## Goal

Exercise the URP Volume path when the world replay installs Universal RP.

## Scope

Use bridges/unity/run_replay_tests.py and a scratch editor helper in bridges/unity/VrcStandIns/World/Editor to configure URP. Keep product pipeline detection and recorded-session assertions intact.

## Acceptance criteria

The world replay verifies Bloom 0.8 and exposure 0.5 with URP active. The built-in replay continues without the helper. Failure to activate URP fails the run.

## Tests and checks to run

Check isolated runner dispatch and failure handling. Hub runs the Unity EditMode suite on disposable projects.

## Risks and edge cases

Package installation alone leaves the pipeline unset. Guard against accidentally changing settings outside marked replay projects and support repeat runs.

## Documentation to update

changelog.d/1279-unity-replay-urp.md

## Outcome

Initial u376u replay failed in RecordedSessionLeavesTheScene at line 1655 with all graphics and quality pipeline references unset.
Mock runner checks passed for isolation, setup failure and retry. Native replay is with Hub.
Hub u376u_results.xml at 03:02:26 UTC records RecordedSessionLeavesTheScene passed with the URP Bloom and exposure checks. The suite still reported independent failures.
The 03:05:57 UTC rerun passed the same Volume checks with 40 passes, zero failures and two skips overall.
