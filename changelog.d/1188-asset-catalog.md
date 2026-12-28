## 2026-12-26 (round 1188): Track generated assets across scenes

**Asked:** Keep track of generated files and their users when assets are shared or renamed.

**Added (task 1188, ADR 0230)**
- The asset catalog preserves source and engine IDs, revisions, fingerprints and scene/object references when a generated file moves.
- Catalog snapshots validate their project, destination, branch and contents before replacing loaded state.

**Checked:** Focused Windows Clang C++17 syntax check for the catalog and catalog tests. Joined editor and engine verification is pending.

<!-- docs/ARCHITECTURE.md -->
after: | `net::Server`, `LineClient` (`core/net_server.cpp`);
| `assets::Catalog` (`editor/artist126/assets/a126_assets_catalog.*`) | Generated asset identity, path, revision and scene references with scoped, checked snapshots | Native receiver persistence | task 1188, ADR 0230 |
