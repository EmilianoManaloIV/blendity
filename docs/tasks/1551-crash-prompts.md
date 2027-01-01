# 1551: Crash reports and right-click prompts

- **Status:** approved
- **Authorization:** owner approved all 36 tasks in the crash reporting plan and verified local installation. No PR.
- **Requirements:** R-01, R-06, R-07
- **Decisions:** ADR 0243
- **Implementation:** planning task coordinates cross-cutting integration and file-disjoint work
- **PR:** withheld by owner

## Goal
Copy private crash reports and context-aware editor requests.

## Scope
Give artists a way to copy the details of a crash or describe an editor change to an AI assistant without having to locate logs or explain which control they clicked.

# In scope

- Show a crash dialog immediately after an editor crash. On the next launch, show the same report again in Blendity Hub. Let users copy the report into a prompt.

- Make reports available inside the editor too.

- Keep completed crash reports locally for 30 days by default. Let users adjust retention and storage limits. Automatic cleanup skips pinned reports indefinitely. Cleaning up a report leaves scene files and recovery copies untouched.

- Right-click any editor element or GameObject to describe a bug, suggest a feature improvement, request a change to that object, or propose a new operation.

- Open the prompt from a context menu, use a keyboard shortcut while hovering over a target, or start in a dedicated prompt window. Keep existing right-click actions available.

- Start with a free-form description. Let artists expand optional fields for expected and actual behavior, steps to reproduce a problem, constraints and acceptance criteria. They can copy the prompt without completing any guided fields.

- Identify related objects, controls, components and operations automatically. Let artists add or remove any of them before copying. For example, a prompt about a joined room could include the adjoining room, their shared Blockout and the Smart Combine operation.

- Include the build version, relevant logs, available stack traces, recent operations, object properties and component dependencies in crash reports and right-click prompts when relevant.

- Keep a rolling history of recent operations locally. Record more detail around errors within the user’s limits for duration, operation count, storage and diagnostic detail. Apply the same privacy protections at every detail level.

- Automatically hide usernames, personal paths, credentials and sensitive identifiers. Use aliases for project and object names. Let users reveal individual names, edit the preview and choose whether to include a screenshot before copying.

# How crash reporting could work

The Hub closes when the editor starts. A small helper could stay open during the session and show the crash dialog if the editor fails. Saving a short local record as the artist works would let the Hub reopen the same report even if the dialog fails. When the cause is uncertain, label the event “Unexpected exit.”

For a crash during Save, the report could say “Save was in progress. Check the scene before continuing.” The write may have finished before the editor confirmed it. A temporary file alone cannot prove the scene is recoverable. Blendity could redact details before writing the local report and use the same aliases throughout.


## Likely files


| Owner | Production files or new modules | Tests |
| --- | --- | --- |
| A · Crash detection | src/app/main.cpp, src/core/launch.cpp, new crash_monitor and platform adapters | tests/test_crash_monitor.cpp |
| B · History | src/editor/hub_shell.*, hub_recovery_page.cpp, new report_store and report_views | tests/test_report_history.cpp |
| C · Events | src/core/core.cpp, new diagnostic_events and history_limits | tests/test_diagnostic_events.cpp |
| D · Targets | src/editor/ui.*, panels.cpp, scene_view.cpp, keymap.cpp, new prompt_targets | tests/test_prompt_targets.cpp |
| E · Prompts | New prompt_composer, prompt_privacy and prompt_preview modules | tests/test_prompt_composer.cpp |
| F · Hub integration | src/editor/editor.*, shared menus, settings registration, lessons.cpp, build manifests, tests/test_main.cpp and shared interfaces | tests/test_report_integration.cpp, stress and verification tools |

New modules go under src/core, src/platform or src/editor according to their role. Each owner writes its own numbered task spec and changelog fragment. Check active worktrees before dispatch. Sequence overlapping files through F. Additional editor panels go through D after the overlap check.


## Artist workflow
Hub and Editor history plus shortcut, context menu and composer.
## Acceptance criteria
Six workstreams can start together after the Hub assigns files. Each owns six tasks. The Hub coordinates shared edits and verifies the combined build. This is a proposed breakdown. No code or installation changes are part of planning.

# First connected tests

Use a disposable project to test two paths early. First, interrupt a save after the editor starts writing. Confirm the immediate dialog and next launch refer to one report. Copy the redacted text and verify the scene and recovery files are untouched.

Then right-click a room after a failed join. Confirm that the prompt names the operation, offers the adjoining room and shared parent under consistent aliases, and lets the artist remove either. Copy the text and compare it with the preview.

# File ownership

| Owner | Production files or new modules | Tests |
| --- | --- | --- |
| A · Crash detection | src/app/main.cpp, src/core/launch.cpp, new crash_monitor and platform adapters | tests/test_crash_monitor.cpp |
| B · History | src/editor/hub_shell.*, hub_recovery_page.cpp, new report_store and report_views | tests/test_report_history.cpp |
| C · Events | src/core/core.cpp, new diagnostic_events and history_limits | tests/test_diagnostic_events.cpp |
| D · Targets | src/editor/ui.*, panels.cpp, scene_view.cpp, keymap.cpp, new prompt_targets | tests/test_prompt_targets.cpp |
| E · Prompts | New prompt_composer, prompt_privacy and prompt_preview modules | tests/test_prompt_composer.cpp |
| F · Hub integration | src/editor/editor.*, shared menus, settings registration, lessons.cpp, build manifests, tests/test_main.cpp and shared interfaces | tests/test_report_integration.cpp, stress and verification tools |

New modules go under src/core, src/platform or src/editor according to their role. Each owner writes its own numbered task spec and changelog fragment. Check active worktrees before dispatch. Sequence overlapping files through F. Additional editor panels go through D after the overlap check.

# A · Crash detection

- **A1** Trace Hub launches, direct opens, Full and Lite handoffs, normal exits and test modes. Map each editor to one session.

- **A2** Define how the final interactive process starts a small independent monitor. Exclude probes, tests and recursive launches.

- **A3** Identify clean shutdowns, including intentional early exits. Use platform evidence to distinguish confirmed crashes from unexplained exits.

- **A4** Combine the session record with available exception details, build identity and stack frames. Mark missing information explicitly.

- **A5** Use B’s report ID for the immediate dialog. Retain a next-launch fallback if the helper fails or cannot show UI.

- **A6** Exercise simultaneous editors, forced exits, normal quits, helper failure and repeated startup. Require no false crash alerts on clean shutdown.

# B · Hub and editor history

- **B1** Define a versioned, local report record with a session ID, report ID, timestamps and separate display flags.

- **B2** Publish completed records atomically. Handle partial records, older formats, concurrent readers and unavailable storage.

- **B3** Share the report viewer between the immediate dialog, Hub and editor. Show the last confirmed action and a clear Copy control.

- **B4** On next launch, show the same report once, even if copied immediately. Handle direct scene opens without forcing a trip through the Hub.

- **B5** Default to 30 days. Let artists adjust age and storage limits, pin, unpin and delete. Warn if pins alone exceed the budget.

- **B6** Test expiry boundaries, simultaneous launches and damaged reports. Cleanup must only remove owned, unpinned report data. Verify scene and backup hashes.

# C · Recent operations

- **C1** Define safe event fields for tools, panels, operations, warnings and save phases with E. Separate user text from automatic diagnostics.

- **C2** Keep a bounded rolling buffer. Collapse repeated actions while preserving order, counts and failure context.

- **C3** Increase detail around errors within configurable time, event, storage and detail limits. Never increase access to private data.

- **C4** Persist sanitized events in small batches outside the main editing path. Bound queues and report missing records when writes fail.

- **C5** Connect save start, success and failure through F. Never infer success from a cleared dirty flag or the presence of a temporary file.

- **C6** Test fast edits, repeated errors, low disk space, disabled logging and abrupt exits. Verify no recursive logging or unbounded growth.

# D · Right-click targets

- **D1** Inventory interactive controls, tabs, menus, custom drawing areas, GameObjects and viewport tools. Record each existing right-click behavior.

- **D2** Identify controls by panel, action and property. Resolve the actual visible target, including overlays and repeated labels. Avoid depending on screen coordinates alone.

- **D3** Add Create AI Prompt to existing menus and a remappable hover shortcut. Preserve selection, viewport navigation and text editing.

- **D4** Resolve GameObjects within their scene. Handle nested objects, multi-selection, renamed targets and targets deleted while a prompt is open.

- **D5** Suggest related components, parent objects, neighboring Blockouts and recent operations. Explain each suggestion and prevent cycles or duplicate entries.

- **D6** Test all entry points against the coverage inventory. Flag any element that resolves only to a panel. Never silently substitute a different object.

# E · Prompt composer and privacy

- **E1** Define redaction rules for automatic fields, log excerpts and paths before persistence. Use consistent aliases. Keep credentials out of reports and clipboard output.

- **E2** Offer a bug report, feature improvement, object edit or new operation from one composer with a free-form description.

- **E3** Add optional fields for actual and expected behavior, reproduction steps, constraints and acceptance criteria. Omit empty fields.

- **E4** Let artists add and remove context and selectively reveal available names. Explain when a name cannot be recovered from a redacted report.

- **E5** Preview the final text, flag possible secrets in user text, and make screenshots an explicit choice with a separate visual review. Copy only on request.

- **E6** Use synthetic private data to test disk records, previews, clipboard contents, name overrides, screenshot exclusion and clipboard failures. Verify the pasted text matches the approved preview.

# F · Integration and acceptance

- **F1** Confirm the local source and installed build. Reserve files, write specifications and agree on event, report, target and prompt formats with fixture examples.

- **F2** Register the modules, build targets and tests. Connect only the minimum paths for the two early tests above. Deliver shared changes directly to all owners.

- **F3** Wire up the dedicated window, settings, menus and Learn instructions. Check compact and default widths, keyboard access, focus, scrolling and cancellation.

- **F4** Repeat the real windowed save regression on scratch scenes in Full and Lite with Live Link on and off. Include Save As, reopening, failed writes, and injected interruptions in a disposable test process.

- **F5** Run applicable Windows and Linux groups plus editor checks. Verify platform-specific monitors on each supported OS and label any missing native evidence. Compare normal editing, idle and save performance with the same baseline. Reserve timed work exclusively.

- **F6** Review the combined revision independently. Fix and repeat affected checks. Record coverage gaps, build identity, results and rollback steps. Keep publication and installation separate from plan approval.

# Order and handoffs

1. **Start together.** While F1 coordinates interfaces, A1, B1, C1, D1 and E1 identify requirements and prepare examples. Resolve redaction and identity rules before recording any real event.

2. **Connect early.** A2–A5, B2–B4 and C2–C5 deliver the crash path. D2–D5 and E2–E5 deliver the prompt path. Use synthetic records until both sides of each interface are ready. F2 checks real connections as soon as possible.

3. **Verify in parallel.** Complete B5, each workstream’s sixth task and F3–F4 as their inputs land. Each round proceeds from implementation to independent tests to review in sequence. Run separate rounds concurrently only where files do not overlap.

4. **Check the combined build.** F5–F6 use one revision. Rebuild every affected header consumer and repeat windowed saves after packaging. Keep failing tests and document any unverified platform or target.

# Evidence behind the design

The local 1.2.7 save fix was recorded at tree d3eafb8e492487af68ef29d2a3b43cea1dd1bdc8. The failure involved the progress display while a save was active. See src/editor/editor.cpp, Editor::save_progress_label and Editor::save_job_poll, plus C:/blab/p127/before1550.log and repeat1550.log. Use a synthetic equivalent for ongoing regressions.

src/app/main.cpp routes startup and includes explicit exits. src/core/core.cpp holds Log::add and Log::fetch. src/editor/ui.h exposes clipboard callbacks and optional test recording. These are integration points. The proposed monitor, durable reports and semantic target coverage still need implementation and verification.
## Tests and checks to run
Windowed crash and save checks, both editions, editor and targeted tests.
## Risks and edge cases
Keep user projects untouched. No private uploads, automatic edits or scene recovery.
## Documentation to update
Changelog and Learn.
## Outcome
Pending verification.
