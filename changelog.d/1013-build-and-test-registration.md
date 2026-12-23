## 2026-12-22 (round 1013): Volume Group build and test registration

**Asked:** Support separate delivery of Volume Group modules, tests, stress and bridge checks.

**Changed (task 1013, ADR 0133)**
- Discover optional scene, render and editor sources and numbered test groups on Windows, POSIX and CMake builds. Use directory-specific Windows object names.
- Select individual tests with --group vg124_NNNN and stress with --only vg124. Stage the four bridge packages in CI when the receiver harness is present.

**Checked:** Windows and POSIX registration fixtures with absent, present and removed providers. Dependency-free CMake configuration. Joined binary, sanitizer and package checks remain with the hub.
