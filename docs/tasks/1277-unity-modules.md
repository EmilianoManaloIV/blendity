# 1277: Declare built-in Unity module dependencies

- **Status:** integration
- **Authorization:** 049, 050, 096 Unity receiver compatibility
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** Let Unity resolve required built-in engine modules through the package manifest.
- **Implementation:** Hub
- **PR:** Pending

## Goal

Make the package compile in minimal new projects as well as populated ones.

## Scope

Declare the modules referenced by the receiver in bridges/unity/com.blendity.livelink/package.json. Preserve product version until coordinated packaging.

## Acceptance criteria

No missing engine types when the disposable project manifest includes only the receiver and test framework. Built-in and URP projects execute the replay suite.

## Tests and checks to run

Run bridges/unity/run_replay_tests.py against isolated Unity 2022.3.22f1 projects. Verify normal project detection and package metadata.

## Risks and edge cases

Keep optional third party packages optional. Avoid using user manifests or installed project files.

## Documentation to update

changelog.d/1277-unity-modules.md

## Outcome

Initial scratch replay reported CS1069 for Audio and Physics.
Confirmed both scratch projects reached 41 replay cases after dependency resolution. Failures in the HDR and URP fixtures are tracked separately.
