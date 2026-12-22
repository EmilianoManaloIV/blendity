# 0959: Auto Colliders editor integration

- **Status:** in review
- **Authorization:** owner approval for 0932 through 0970, 2026-12-21, Hub dispatch 0959
- **Requirements:** R-01, R-02, R-03, R-08, Q-05
- **Decisions:** ADR 0196 and 0932
- **Implementation:** assigned editor integration worker
- **PR:** Hub publication pending

## Goal
Preview and refit evaluated geometry without installing stale results. Apply a reviewed set in one undoable edit.

## Scope
Connect inspector, overlay, jobs, fitting, part edits, navigation, batch and persistence. Their algorithms, controls, file formats, registration and builds belong to producers and Hub.

## Likely files
src/editor/editor.h, editor.cpp, editor_commands.cpp if needed, src/editor/ac123/controller.{h,cpp}, tests/ac123/test_editor.cpp.

## Acceptance criteria
1. Newer requests, changed geometry including F9, cancellation, history and scene switches invalidate older previews.
2. Manual preview leaves saved shapes untouched. Opt-in refit responds to edits. Refuse competing singles and over-budget replacements.
3. Apply revalidates current inputs and commits one Undo step. Unrelated objects stay unchanged.
4. Existing editor and physics tests and editor stress show no regressions.

## Tests and checks to run
Hub runs Auto Colliders editor tests, editor and physics on Windows and Linux, editor stress, full CI and joined interactive F9, switch, batch and cancellation replay. Worker runs isolated source checks.

## Risks and edge cases
Repeated IDs after reopen, late jobs, modifier evaluation, pending edits and cancellation during Play transitions.

## Documentation to update
changelog.d/0959-editor.md and guidance via 0969.

## Outcome
Independent review approved the initial six cases and controller at tree 0a807cf5 for joined verification. The follow-up replaces the earlier blanket exclusion refusal with asynchronous regeneration for complete independent shells and rollback on failure. The independent tester added three cases for routes, repeated protection and shell exclusion. A tenth case covers the warning before applying split parts without face associations and safe refusal on later refit. Include the 0956 Inspector follow-up for the in-scroll controls. Required segments constrain the current preview through Apply and use world-space sweeps on every candidate and part edit. The 0954 overlay consumes measured aggregate data and local probes. Clang syntax checks use producer headers through a temporary virtual filesystem.

Source checks covered lifecycle hooks, installation order and producer declarations. The changelog check and staged whitespace check passed. Native runs, interactive replay, editor stress, large-mesh drag responsiveness, joined review and CI remain with Hub. Project tests use separate scratch editors. F9 tests use the key and the console adjustment path. The controller route API requires a caller-supplied supported graph. Automatic refit watches one owner and requires explicit Apply. Topology keys are based on corner indices and cannot guarantee semantic identity after renumbering.

## Approved follow-up before integration
Hub requested reconciliation with 0954, 0955, 0956, 0958 and 0960. Add reachable Inspector actions for a supported world route, pending part operations, multiple protected boxes and complete independent shell exclusions by face. Preserve reviewed edits on a refused regeneration. Verify overlay, refit and budget wiring and document remaining dependencies. 0956 owns export hooks.
