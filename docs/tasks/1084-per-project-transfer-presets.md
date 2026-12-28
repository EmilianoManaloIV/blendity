# 1084: Per-project transfer presets

- **Status:** in review (approved for dispatch)
- **Authorization:** Owner-approved 1.2.5 plan, Hub brief 1084 on 439a18a3
- **Requirements:** R-01 and R-07 via workspace 1083, R-06 unchanged interchange, Q-03 through Q-06
- **Decisions:** ADR 0055, 0086, 0123, 0134
- **Implementation:** assigned 1084 worker
- **PR:** Hub integration

## Goal
Remember transfer choices independently for each destination in a Blendity project.

## Scope
Persist a versioned project sidecar keyed by stable destination ID. Missing settings inherit
1.2.4 sync unchanged. Explicit saves only. No scene edits or undo records, discovery changes,
wire negotiation, renderer changes, transfer execution or UI. Call outside the frame loop.

## Likely files
- src/editor/ll125/ll125_presets.h and .cpp
- tests/ll125/test_1084.cpp

## Acceptance criteria
1. Reopen distinct presets for two Unity projects and isolate the same ID across source roots.
2. Round trip category filters, scope kind and exact ID, renderer, quality and three budgets.
3. Absent file or destination inherits existing behavior. Reject invalid or damaged settings
   without replacing good data or applying another destination's settings.

## Tests and checks to run
Run isolated filesystem fixtures and ll125_1084 via 1123. Hub verifies joined editor,
responsiveness and platform suites, legacy sync and peer switching with 1083.

## Risks and edge cases
Use stable IDs from 1063 and scope semantics from 1070. Recheck capabilities separately.
Serialize writes per project. Never infer permission from stored preferences.

## Documentation to update
changelog.d/1084-per-project-transfer-presets.md

## Outcome
Independent test engineer wrote four filesystem cases. Independent reviewer approved
after fresh staging names and per-run scratch isolation. Windows Clang 21 C++17
syntax checks passed for module and tests. Changelog check passed. Native execution,
joined verification and CI remain with Hub. An interrupted save may leave a staging
directory. Subsequent saves use fresh names and leave abandoned files untouched.

## Joined integration on 1d61cbe49
Hub authorized the UI extension to the original scope. Update src/editor/livelink_window.cpp,
ll125_presets.*, ll125_workspace.* and tests. Offer dynamic regional choices and explicit
application to the current unique session through 1081. Show the exact scope and budget
semantics, distinguish saved drafts from sender acceptance and explain full-scene legacy
fallback. Never silently broaden a stale selection. Verify unsupported and legacy paths,
switching, budgets and persisted scope identity. No builds in this slot.

Joined outcome. Save and Apply to session are separate. Regions cover supplemental assets.
Reloading a room or collection requires an explicit hierarchy choice because scene-local IDs
can collide. Independent test-engineer added dynamic persistence and real Sessions cases.
Reviewer requested that hierarchy guard and approved the correction with regression coverage.
Inventory and fragment checks passed. Requires joined j1081 grid and sender changes before
compilation. Hub to execute ll125_1081, ll125_1083, ll125_1084 and the editor checks.
