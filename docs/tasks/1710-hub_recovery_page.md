# 1710 macOS hub_recovery_page
- **Status:** in review
- **Authorization:** Owner requested release failure repairs.
- **Requirements:** Preserve installed editors, archive safety and matching native history receipts.
- **Decisions:** No architecture changes
- **PR:** #557
- **Implementation:** Implementer with Hub verification
## Goal
Diagnose and fix macOS test failures in tests/test_hub_recovery_page.cpp in job 164381908959. See C:/bdwork/164381908959.log.
## Scope
|Owner|Files|
|---|---|
|Implementer|tests/test_hub_recovery_page.cpp, this spec and changelog.d/1710-hub_recovery_page.md. Ask Hub to extend to relevant product files if needed.|
|Hub|Builds and native verification|
## Acceptance
Identify the platform-specific cause. Retain existing assertions and cover fixes. No platform skips or looser tests. Check against the owning code.
## Verification
Run the affected tests on Windows and Linux with Hub. Require hosted macOS verification.

## Evidence
macOS job 164381908959 failed six connected restore cases at tests/test_hub_recovery_page.cpp:384. The Hub reproduced those same failures with a symlink in the Linux scratch path in C:/bdwork/audit1650/repro1710.log. The original fixture used an absolute scratch path. A path such as /var can name the same directory as /private/var while retaining different text. Hub selection canonicalizes the project in src/editor/hub_shell_recovery.h:156 and stores the revision under that canonical project. Live Link uses the supplied root in src/editor/livelink.cpp:4233. The cache key in src/editor/history_session.cpp:14 hashes the lexical path, so the two spellings selected distinct history directories.

The fixture now opens the created project using its canonical path, matching startup in src/editor/hub_open.cpp:61 and editor initialization in src/editor/editor.cpp:195. The Live Link window checks the project, scene and cache before requesting a restore in src/editor/livelink_window.cpp:1258. Each connected test now checks that the Hub and receiver use the same directory and reports the restore status on missing preview. The existing byte, source and receipt checks remain. The combined Hub tests passed 1,226 checks on Windows Full and 1,228 each on Linux with direct and aliased paths. See C:/bdwork/win1710.log, C:/bdwork/audit1650/direct1710.log and C:/bdwork/audit1650/alias1710.log. Hosted macOS remains pending.
