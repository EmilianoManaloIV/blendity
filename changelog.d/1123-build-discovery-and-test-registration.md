## 2026-12-22 (round 1123): Live Link native discovery

**Asked:** Register independently delivered Live Link modules and unit groups across build configurations.

**Changed (task 1123, ADR 0133)**
- Discover scene and editor sources and select numbered suites with --group ll125_NNNN on Windows, Bash and CMake builds.
- Include each suite in the sanitizer shards and check the joined file inventory against the assigned sources.

**Checked:** Isolated Windows, Bash and CMake discovery with 29 modules and 29 suites and after suite removal. Baseline shard validation passed. Native, sanitizer and stress results await Hub qualification.
