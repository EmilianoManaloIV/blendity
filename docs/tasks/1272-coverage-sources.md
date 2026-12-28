# 1272: Index registered volume and artist test sources

- **Status:** in review
- **Authorization:** Hub assignment under the approved 1.2.6 pass, extended for the 1264 workspace controls and lighting fixture.
- **Requirements:** R-14, required route and widget coverage.
- **Decisions:** ADR 0056, ADR 0166, ADR 0123. Existing audit policy applies.
- **Implementation:** Hub tooling implementer.
- **PR:** Pending Hub integration.

## Goal

Report the existing Volume Groups command and Apply to Compatible widget tests in the coverage map. Preserve widget tracking after the workspace layout change.

## Scope

- In: match the volume and artist test source patterns from build.sh and build.bat. Scan literal workspace control labels and test the advanced Lighting action.
- Out: baseline changes, changes to route matching, runtime tracing and other test families.

## Likely files

- tools/test_coverage_map.py and tools/test_test_coverage_map.py.
- tests/artist126/interface/a126_interface_test_access.cpp.

## Acceptance criteria

1. Include four-digit vg124 groups, their built support directories and artist126 owner sources alongside root tests.
2. Ignore unrelated files, wrong depths, test titles and comments. Removing witnesses must still fail coverage.
3. Verify both reported gaps close with the existing widget baseline.
4. Track literal workspace buttons, including Edit UVs. Ignore dynamic labels, descriptions and other lists. Verify Open Render is disclosed and activated by keyboard.

## Tests and checks to run

Run py -B tools/test_test_coverage_map.py and py -B tools/test_coverage_map.py --check --widget-baseline.
Run the interface group in the joined Hub build. No geometry or stress section applies.

## Risks and edge cases

Keep traversal bounded to compiled source patterns. Duplicate titles in separate files must preserve both witnesses.
Static matching cannot prove execution.

## Documentation to update

Record results here and in changelog.d/1272-coverage-sources.md.

## Outcome

The original CLI exited 1 with an empty volume_groups command and a new Apply to Compatible gap.
After 1264 moved the Materials controls, the audit also reported a stale Edit UVs gap.
The scanner now takes literal button labels from workspace_controls in material_window.cpp and panels.cpp.
The existing Edit UVs and Assign to Selection gaps remain tracked. The new Open Render test focuses
the recorded button by label, then checks Enter dispatches the render ID in the accessible panel fixture.
This exercises the panel separately from the editor's dock routing.

All ten isolated CLI tests and six tests in tests/artist126/uiwire/test_editor_layout.py passed.
The repository audit exited 0 with 4,936 indexed tests, 401 required entries covered and 169 of
222 widgets undriven, matching the unchanged baseline. The native fixture passed
clang++ -std=c++17 -D_CRT_SECURE_NO_WARNINGS -fsyntax-only tests/artist126/interface/a126_interface_test_access.cpp.
Run the a126_interface group in the Hub build to verify runtime behaviour.
Seven tests in tests/vg124/test_{1026,1032,1035}.cpp matched volume_groups. One test in
tests/artist126/components/a126_components_acceptance.cpp matched Apply to Compatible.
tests/test_main.cpp registers VG124_TEST and A126_TEST through generated includes.
tests/artist126/components/a126_components_tests.cpp calls test_a126_components_acceptance().
The audit checks source evidence only. Independent review and joined verification remain with the Hub.
Independent review confirmed workspace routing. Exclude fully commented calls. Ten regression tests and the native-source inventory passed after integration.
