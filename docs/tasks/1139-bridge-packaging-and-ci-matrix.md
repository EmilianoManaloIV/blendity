# 1139: Bridge packaging and CI matrix

- **Status:** in review
- **Authorization:** owner 1.2.5 plan, Hub brief 1139 at 439a18a3
- **Requirements:** Q-03 package regression tests. R-01, R-06 and R-07 editor, interchange and input surfaces unchanged. Offline packaging introduces no frame work or scene edits under Q-04 through Q-06.
- **Decisions:** ADR 0123 fragments and ADR 0134 CI
- **Implementation:** packaging worker 1139
- **PR:** Hub integration

## Goal
Build a consistent 1.2.5 set for four receivers while preserving existing asset identities.

## Scope
Include manifests, validation, both Unity formats and three ZIPs, CI. Exclude protocol changes, editor installation and release publication.

### Joined integration at 48a814e1
Hub authorized verification of all 80 joined rounds. Restrict this follow-up to package tools, tests and this spec. Exercise the release commands on a clean export, check actual discovery and asset compatibility, report receiver-owned defects separately, and rerun with available producer commits in isolated scratch. No editor builds or installations.

## Likely files
tools/test_package_bridges.py (Hub reassignment), tools/package_bridges.py, tools/unity_meta.py, tools/ll125/packages/, four bridge manifests and .github/workflows/release.yml.

## Acceptance criteria
1. Produce five repeatable archives from a clean tree with matching versions and canonical Unity GUIDs in both formats.
2. Check Unity assemblies, Godot resources and UID companions, Blender registration entry points and Unreal editor/runtime declarations and sources.
3. Reject invalid inputs before replacing outputs. Exercise isolated clean extraction and upgrade preserving unrelated project data. Keep release assets unchanged.

## Tests and checks to run
Run unity_meta.py --check and package_bridges.py on a clean archive, Python regression tests and workflow checks. Hub verifies joined revisions, actual clean and upgrade editor installs, runtime discovery, registration and export on assigned machines. No geometry stress impact.

## Risks and edge cases
Missing sidecars, stale archives, duplicate IDs, version drift, optional renderer dependencies and interrupted writes. Preserve baseline paths. Route missing companions to asset owners.

## Documentation to update
changelog.d/1139-bridge-packaging-and-ci-matrix.md including tools guidance.

## Outcome
Windows archive and bad-source tests passed. Independent isolated extraction and repeat extraction preserved unrelated files and matched 38 Unity GUIDs. Joined Godot UID and discovery checks await receiver owners. Hub holds editor tests and hosted CI.

Joined follow-up at 48a814e1 verified the four 1.2.5 discovery reports and descriptor identities against 439a18a3. All 125 prior receiver paths remained present and all 46 prior companion files were byte-identical. The release inventory now checks feature modules even if both the source and its sidecar disappear, and reports missing inputs together. The clean joined export lacks Unity Photometry.cs.meta and Godot link_skin_follow.gd.uid. Independent rejection and isolated recovery probes passed. Producer fixes and real installation evidence remain separate gates in the Hub return.
