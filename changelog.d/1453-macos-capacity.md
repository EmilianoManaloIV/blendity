## 2026-12-27 (round 1453): Keep macOS checks on one runner

**Changed:** The macOS build, unit tests and quick stress test now share one runner allocation. Each suite downloads the build artifact into a fresh checkout. The protected check requires both suites to pass whenever a build is required.

**Checked:** Offline workflow checks cover artifact isolation, failure handling and the documentation-only bypass. Hosted execution remains pending.
