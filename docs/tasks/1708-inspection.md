# 1708 Unity inspection progress
- **Status:** in review
- **Authorization:** Owner requested release failure repairs.
- **Requirements:** Preserve Live Link preview progress and read-only behavior.
- **Decisions:** No architecture changes
- **PR:** #557
- **Implementation:** Implementer, Hub verification
## Goal
Observe the immediate inspection toast without racing completion in the next editor frame. Job 164374755658 failed at tests/test_livelink.cpp:3811 while 164361935031 passed.
## Scope
|Owner|Files|
|---|---|
|Implementer|tests/test_livelink.cpp, this spec and changelog.d/1708-inspection.md|
|Hub|Native tests, CI|
## Acceptance
Require the exact newest progress text immediately, prove the job is pending, poll to completion and retain package absence. Check a successful preview result. Explain the frame advance. Do not relax other tests or add sleeps.
## Verification
Run 1570 on Windows and Linux with real bridge files, review and verify CI.

## Evidence
The previous assertion called last_toast, which advances the editor by a frame. Editor::bridge_job_poll in src/editor/livelink_install.cpp can publish a completed report on that frame. The command posts the inspection toast synchronously and retains the job until polling. The test now checks the pending job and the exact message directly, then checks the successful missing-package report after polling. The report format comes from ll125::install_bridge in src/editor/ll125/ll125_installer.cpp. Five consecutive runs passed on each of Windows Full and Linux with real bridge files (38 checks per run). See C:/bdwork/win1708.log and C:/bdwork/audit1650/test1708.log.
