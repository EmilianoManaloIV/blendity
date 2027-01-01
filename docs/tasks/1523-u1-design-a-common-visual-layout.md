# 1523: Design a common visual layout

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task U1 for local implementation
- **Requirements:** Q-03
- **Decisions:** ADR 0145 and 0184. Owner startup direction supersedes the old picker.
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Design a common visual layout as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for U1 is the behavior below. Dependencies include C7.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/editor/hub_shell.h, src/editor/hub_shell.cpp and tests/test_hub_shell.cpp. Hub owns shared registration. U2-U7 supply page factories, H1 supplies startup types, H8 resolves targets and C7 supplies status rows.

## Acceptance criteria
1. Keep frequent actions visible and advanced settings expandable. Test keyboard focus, clear labels, contrast, scaling and narrow windows.
2. Start at Projects before Editor construction. Navigate all eight sections. Isolate advanced settings per section and keep the active section across resizing.
3. Defer open requests until after drawing. Cancel stays in the Hub. Route recovery and version choices using H8. Never create or change a project from shell navigation.
4. Verify using headless UI frames and platform events, including invalid input and repeat navigation. Native launch and joined groups require Hub scheduling.

5. Hub follow-up authorizes production factory bindings. Explicitly select a closed scene, resolve its project cache via L4, and bind U6 before creating the page. Use R4 with the original trusted scope and isolated recovery inputs. Reject changed files and linked paths. Never start a live mesh transaction before Editor startup. Include src/editor/hub_shell_recovery.h as a task-specific implementation header.

## Tests and checks to run
Exercise the acceptance case and a failure path in scratch. Run affected groups and relevant stress sections under hub coordination.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1523-u1-design-a-common-visual-layout.md

## Outcome
Local candidate on 5e67f8624. Shell::frame and startup::run_prompt provide the pre-editor window, eight destinations, compact picker, F6 focus and per-page scroll and expansion. Shell::resolve consumes H8 outcomes after each frame. No project writes in the shell.

Static inspection matched each Section with one factory dispatch and found default bright-text contrast of 4.963 to 12.937 against the five tested backgrounds in ui.h. py tools/dev/changelog.py check passed with 471 fragments. Five tests in run_hub_shell_tests cover navigation, keyboard actions, compact layout and dispatch outcomes. Builds, test execution, real page integration, independent verification and native launch remain pending the Hub resource slot. Hub owns registration and combined testing. No geometry changes.
Follow-up. hub_shell_recovery.h Binding::draw selects an explicit closed scene off the draw thread and binds the L4 cache and R4 visit callback to U6. Visit copies the local revision registry and scoped reference files to an exclusive scratch folder because opening Provider claims a revision range and Store::restore changes its input. Pinned::visit serializes access, checks current scene bytes and registry, checkpoints before atomic publication, and leaves the source cache to R7 expiry. The closed-scene fixture exercises actual reference deletion, listing, restoration, saved reload and stale-file refusal. No cross-process Editor save lock or engine transaction owner exists in U1. The artist must close the project first. Runtime results pending.
