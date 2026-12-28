## 2026-12-25 (round 1286): Check newly joined native test headers

**Asked:** Verify the clean Windows build with all artist modules joined.

**Fixed (task 1286)**
- Resolve both recovery test headers relative to the source. Add a check for missing quoted includes across the joined native artist test files.

**Checked:** Both Python tests passed and Clang accepted the recovery unit without a custom include path.
