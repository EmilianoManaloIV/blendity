# 1078: Dirty lighting and automatic rebake

- **Status:** approved for dispatch
- **Authorization:** owner approved 1.2.5 plan, Hub assignment 1078 at 439a18a3
- **Requirements:** R-05, R-06, R-10, R-11, Q-03 through Q-06
- **Decisions:** ADR 0010, 0098, 0183
- **Implementation:** sender worker 1078
- **PR:** Hub integration

## Goal
Keep indirect lighting current across rooms and avoid repeating expensive bakes during edits.

## Scope
Use a conservative scene revision across receivers and guard publication. Debounce existing opt-in Auto Generate. Preserve manual lighting, imported data and legacy peers. Destination jobs and wire formats belong to other tasks.

## Likely files
src/editor/lighting.cpp, src/editor/ll125/ll125_dirty.*, tests/ll125/test_1078.cpp

## Acceptance criteria
1. An emitter, sky or sun change invalidates dependent lighting throughout the scene.
2. Submit once after a quiet second. Cancellation blocks automatic retry for unchanged inputs.
3. Superseded jobs cannot replace the previous result.

## Tests and checks to run
CPU revision, burst, cancellation and recovery fixtures. Hub runs joined Lighting, Editor, Live Link and editor stress on supported platforms and checks GPU publication.

## Risks and edge cases
Scene switches, edits during upload, animation, undo, imported Unity data and stale temporary files.

## Documentation to update
changelog.d/1078-dirty-lighting-and-automatic-rebake.md

## Outcome
Independent CPU simulation covered 1,000 revisions, one submission, cancel, recovery and invalid clocks.
Independent review found directional retry suppression, a material fixture missing touch and cache churn.
The scheduler now includes output mode, fixtures touch materials and the digest cache scales with live clouds.
Run blendity_tests --group ll125_1078 on the joined revision. Editor, GPU, persistence, stress and CI remain with Hub.
