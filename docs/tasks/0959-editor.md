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

## Approved moving body correction
Hub requested parity with the 0953 standard Play path after joined review. Match the selected preset to an enabled dynamic or kinematic Rigidbody at snapshot and at installation. Missing or disabled bodies are static. Reject invalid body settings, moving sensors, unresolved materials, heterogeneous moving filters and stale body changes without modifying saved compounds or falling back. Cover single and batch requests, invalid edits, body changes after preview, and history. 0956 owns Inspector gating. Hub owns native verification.
Standard Play has no named physics material registry. Preserve existing names and pending static material edits. Refuse unresolved Apply with an actionable explanation, without clearing names, mutating saved data or substituting default collision.

Four independent cases bring the total to fourteen. They cover missing, disabled, dynamic and kinematic bodies, invalid settings, stale single and batch Apply, moving sensors, filters and named material recovery. The route test now edits a layer so material refusal has its own test. The 0956 Inspector uses body_problem for single and batch admission. The editor uses the 0953 standard Play physics plan before writing. Jolt shape construction, allocation, inertia, contacts and fallback behavior require the joined Hub run.

## Approved material fixture correction
Hub reported one failure in 7,371 checks on the moving snapshot at tests/ac123/test_editor.cpp:519. Confirm the pending fixture edit reaches history before recording baseline depth. Check component presence, exact bytes and history independently for failed batch and single Apply, then verify explicit clearing adds one reversible step. No product change. Hub reruns the native test.

## Approved joined Undo identity correction
Hub requested investigation of joined-e38/35.md. Confirmed at e38af8a5 against ADR 0202 and task 0932, line 40. A restored component or an empty owner previously supplied the entire allocation floor. A new split after Undo could therefore reuse committed part IDs. Retain the maximum committed ID per owner across history and cancellation for this document. Seed detached fits, refits and gestures without changing restored bytes. Reset on document replacement. Check branch splits, batch, exact Redo, cancellation, exhausted IDs and new document isolation. No change to allocator semantics, persistence format or other owners’ files.

## Approved distance controls correction
Hub requested the 0956 distance controls be connected before joined verification. Carry both double metre limits through profile encoding and every detached fit. Reject stale edits and Apply after either value changes, including invalid text that retains the previous parsed value. Check exact saved values, single and batch invalidation, automatic and manual refit, and distance refusal advice. 0956 owns the fields, preset defaults and restoration. 0958 and 0944 own the distance tests. Hub runs native checks.
