## 2026-12-25 (round 1274): Resolve artist test headers in clean builds

**Asked:** Fix the missing asset headers in the first Windows test build.

**Fixed (task 1274)**
- Asset, quality and transport tests now locate project headers relative to the test file. Existing compiler search paths and test behavior stay unchanged.

**Checked:** Nine separate Clang C++17 compiles passed without adding src to the include path. All 194 quoted includes in artist test sources and headers resolved locally. The joined MSVC rerun is pending.
