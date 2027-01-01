## 2026-12-31 (round 1710): Use the opened project path for recovery tests

**Fixed** Connected mesh recovery tests now use the canonical project path that Hub opens. A temporary folder alias could give the test receiver a different history directory from the one holding the selected revision.

**Checked** Reproduced six macOS preview failures with a Linux scratch folder alias. Each test now checks the shared cache path before verifying the original mesh, preview bytes and recovery receipts. The combined Hub tests passed 1,226 checks on Windows Full and 1,228 each on Linux with direct and aliased paths.
