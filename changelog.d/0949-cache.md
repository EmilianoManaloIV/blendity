## 2026-12-21 (round 949): Reuse detached Auto Collider fits

**Asked** Reuse repeated geometry without carrying edits or owner identity between instances.

**Changed (task 0949, ADR 0196)** Added an optional in-memory cache for validated local fits. It compares evaluated geometry and settings, copies results for each owner and drops dirty regions or least recently used entries.

**Checked** Clang checked the cache syntax against the 0932 headers. Native tests, integrated fitting and editor stress await Hub verification.
