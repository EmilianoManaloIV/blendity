# 1709 macOS hub_newproject
- **Status:** in review
- **Authorization:** Owner requested release failure repairs.
- **Requirements:** Preserve installed editors, archive safety and matching native history receipts.
- **Decisions:** No architecture changes
- **PR:** #557
- **Implementation:** Implementer with Hub verification
## Goal
Diagnose and fix macOS test failures in tests/test_hub_newproject.cpp in job 164381908959. See C:/bdwork/164381908959.log.
## Scope
|Owner|Files|
|---|---|
|Implementer|tests/test_hub_newproject.cpp, src/core/hub_editors.cpp (extension approved by the Hub), this spec and changelog.d/1709-hub_newproject.md.|
|Hub|Builds and native verification|
## Acceptance
Identify the platform-specific cause. Retain existing assertions and cover fixes. No platform skips or looser tests. Check against the owning code.
## Verification
Run the affected tests on Windows and Linux with Hub. Require hosted macOS verification.

## Evidence
The macOS job 164381908959 failed both archive checks at tests/test_hub_newproject.cpp:401 and :406. The Hub reproduced both failures under a path alias in C:/bdwork/audit1650/repro1710.log. The Hub resolves its preferences directory through hub_projects::preferences(), which normalizes the override. Editor discovery previously used the original spelling. On macOS a temporary path under /var can resolve to /private/var. The two names then disagree at the lexical archive path check in manage_libraries.

Editor discovery now normalizes the absolute override before building library paths. The existing archive identity, directory and file checks still run. The test passes an alias to discovery and checks the canonical path, then exercises cancellation, confirmation, archive contents and launcher preservation. Windows uses a dot component and POSIX uses a directory symlink.

The Hub ran the combined installation, editor, projects and recovery page groups. Windows Full passed 1,226 checks in C:/bdwork/win1710.log. Linux passed 1,228 checks each under direct and aliased test roots in C:/bdwork/audit1650/direct1710.log and C:/bdwork/audit1650/alias1710.log. Hosted macOS verification remains pending.
