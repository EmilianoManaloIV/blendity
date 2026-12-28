## 2026-12-25 (round 1255): Discover artist modules in clean builds

**Asked:** Build the joined editor and bridge packages from pinned sources.

**Changed (task 1255)**
- Windows batch, Bash and CMake pick up optional artist modules, tests and stress sources. Each test owner gets one runner group and one sanitizer shard assignment, including owners with several source files.

**Checked:** An isolated fixture passed with MSVC and Clang on Windows, including an empty tree, removal and a missing entry point. All 141 existing groups appeared exactly once across six shards. Joined clean builds and package checks remain pending.
