# 1470: Discover side-by-side editors

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task H4 for local implementation
- **Requirements:** Q-03
- **Decisions:** ADR 0033 (optional Full program and per-build downloads)
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Discover side-by-side editors as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for H4 is the behavior below. Dependencies include C1.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/core/hub_editors.h, src/core/hub_editors.cpp and tests/test_hub_editors.cpp. Hub owns test and UI wiring.

## Acceptance criteria
1. List available versions and optional libraries. Register two test versions in isolated paths and prove neither replaces the stable installation.
2. Preserve existing project data and unaffected behavior.
3. Discover the running installation and Windows Inno installations, read explicit registrations from local preferences, and omit missing programs. Identify bundled and downloaded Full programs separately without executing them.
4. Persist registrations for verified version directories outside the installations themselves. Refuse conflicting registrations, unsafe version names and unavailable editors. Repeat registration of the same editor is harmless.

5. Keep the original installation current after Lite hands off to downloaded Full. Open projects with unset and exact preferences locally. Reject resolved registry paths inside the installation, including aliases, before directory creation. The approved repair includes src/core/launch.* and src/app/main.cpp.

## Tests and checks to run
Run test_hub_editors (BLENDITY_TEST_FILTER="Hub editors:") and editor on Windows and Linux in the joined build. Check Inno entries on Windows. No geometry stress applies.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1470-h4-discover-side-by-side-editors.md

## Outcome
Implemented in src/core/hub_editors.cpp on 5e67f8624. discover() reads the running build (releases::version), per-user and machine Inno uninstall records and local registrations. register_editor writes only a new preferences/editors/<version>.editor file. Full program locations follow launch::hand_over and ADR 0033. Registration uses the version supplied by the installer. It does not verify a binary or load libraries.

tests/test_hub_editors.cpp uses disposable directories with marker files for the launchers and Full programs. It covers two additional registrations, unchanged stable bytes, library locations, repeat and conflicting choices, interrupted entries and removal. py -B tools/dev/changelog.py check passed for 471 fragments. Hub test registration, builds, native installation evidence and independent review remain pending under C:/blab/p127/HUB.md. No publication.
