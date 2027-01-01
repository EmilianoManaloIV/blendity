## 2026-12-28 (round 1536): Prepare the local Windows 1.2.7 distribution

**Asked:** Build Full and Lite from the reviewed source and verify their contents and launches before local delivery.

**Changed (task 1536)**
- Aligned the application, installer example and four bridge descriptors and discovery labels at 1.2.7. Unreal uses plugin revision 7. Live Link protocol versions stay unchanged.
- Added a Windows packaging command that checks the combined review, copies the reviewed source into separate build folders and inventories the binaries, runtime files, shaders, licenses, manual, guides and bridges. It records file hashes only after checking both isolated launches.

**Checked:** Offline package tests exercised bridge contents, wrong versions, swapped binaries, stale files, missing libraries, invalid shaders, launch failures and PNG frames with missing or incomplete scanlines. Full and Lite builds and native launches require the Hub window. No geometry changes.
