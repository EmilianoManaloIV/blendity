# 1474: Open projects and files

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task H8 for local implementation. Hub approved the independent preflight repair
- **Requirements:** Q-03
- **Decisions:** ADR 0184
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Open projects and files as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for H8 is the behavior below. Dependencies include H1, H3, H5, H6, H7.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/editor/hub_open.h, src/editor/hub_open.cpp and tests/test_hub_open.cpp. H1 owns argument routing, U1 the prompt window, U3 version choice and U6 loose-scene recovery. The hub owns registration.

## Acceptance criteria
1. Test normal launch, explicit project, scene double-click, missing version, offline recovery and malformed inputs. Launch only one editor without a Hub loop.
2. Preserve existing project data and unaffected behavior. Resolve Blendity.project or legacy Assets/Scenes roots without project creation. Permit explicit Locate for an external loose scene.
3. Consult H5 for project and scene opens. Return Open only for this editor. Dispatch a selected installed editor once via start_program and return Handled. Refuse a repeat handoff.
4. Return Recovery or Installations to the active U1 window. Direct launches can start one prompt. Reject invalid paths, bad manifests and unrelated files before editor initialization.
5. Reject a broken CRLF and truncated Zstandard headers before any prompt or process, preserving the original bytes. Retain the independent regressions.

## Tests and checks to run
Exercise the acceptance case and a failure path in scratch. Run affected groups and relevant stress sections under hub coordination.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1474-h8-open-projects-and-files.md

## Outcome
Implemented in src/editor/hub_open.cpp. dispatch_installed uses hub_versions::resolve, checks the selected executable and invokes sys::start_program once for an external selection. open_target delegates prompts to U1 run_prompt. Scene preflight checks the text header or Zstandard signature. The selected editor retains full scene parsing.

Independent repair for AC1/4/5 in scene_header and compressed_header verifies LF or complete CRLF, the Zstandard header and room for the first block. Decompression and subsequent blocks remain the selected editor's responsibility. Python 3.14 compression.zstd decoded the new raw-block fixture. A Python replay refused both reported failures and all 41 truncated fixture prefixes and accepted four generated compressed samples. The independent regression remains intact. Joined H1 startup::route now consumes --editor-handoff by inspection. Eight cases await joined Windows/Linux execution and interactive smoke under the Hub build schedule. No geometry stress applies.
