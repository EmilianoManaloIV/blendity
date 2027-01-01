# 1714 Windows long mesh history paths
- **Status:** in review
- **Authorization:** Owner requested release failure repairs.
- **Requirements:** Lossless mesh history in user folders
- **Decisions:** Preserve existing layout and validation
- **PR:** #557
- **Implementation:** Implementer, Hub verification
## Goal
Repair long paths in Windows history storage. Hosted job 164421529292 failed under C:/Users/runneradmin/AppData/Local/Temp/blendity_tests/run-17987828471595890-34485. The Hub reproduced this with an equivalent long test root (C:/bdwork/before1714.log).
## Scope
|Owner|Files|
|---|---|
|Implementer|src/core/link_history.cpp, src/core/link_history_path.h, src/editor/history_session.cpp, tests/test_link_history.cpp, tests/test_link_history_session.cpp, this spec and changelog.d/1714-history.md|
|Hub|Builds, native tests and CI|
## Acceptance
Keep full hashes, same storage and existing directory, symlink and corruption protections. Use extended absolute paths on Windows after validation where needed. No global policy change. Cover >260 character blob paths with store, read and cleanup. Preserve behavior on other platforms. Report any other failures.
## Verification
Hub runs Windows and Linux history, budget, connected mesh recovery and paired save tests with long scratch roots.

## Evidence
The Windows runner used an 82-character scratch root. A session folder, preferences folder, mesh-history folder and 64-character project hash bring the cache path to 192 characters. A SHA-256 blob name extends it to 262. A frozen revision's pending file reaches 276. The Hub reproduced failed backups in C:/bdwork/before1714.log.

The cache_path helper validates both the supplied and canonical paths before converting the Windows drive or UNC path to extended native form. The Hub approved extending this handling to Session::pins and the two tests that inject a damaged blob. Those tests use native path joining because fs::join in src/core/core.cpp produces generic separators. The new regression verifies the full hash, binary read, expiry and remaining index on a path beyond the legacy limit. Windows Full and Lite each passed 4,979 checks at the CI path length. Both paired delivery cases passed 45 checks on Full. After independent review, a separate index retention assertion passed in the 60-check Full group and 4,980-check Linux run. See C:/bdwork/win1714b.log, win1714c.log, afterlate1714.log, lite-tests1714.log and audit1650/direct1714.log. Hosted verification pending.
