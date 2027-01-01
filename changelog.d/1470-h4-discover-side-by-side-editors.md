## 2026-12-28 (round 1470): Discover side-by-side editors

**Asked:** List local editor versions and optional libraries without replacing a stable installation.

**Added (task 1470, ADR 0033)**
- Discover the current launcher, Windows installer entries and explicitly registered launchers. Track bundled and downloaded Full programs separately. The launcher still checks whether libraries load.
- Store a version's directory in local preferences without changing the installation or opening a project.

**Fixed during review**
- Keep the originating editor current when Lite starts Full from the download cache. Reject registration folders that resolve inside the installation before writing anything.

**Checked:** Added isolated registration, conflict, interrupted record and missing launcher cases in test_hub_editors. Native execution awaits the coordinated build.

<!-- docs/ARCHITECTURE.md -->
after: | `net::get`, `download`, `sha256` (`core/net.cpp`)
| `hub_editors::discover`, `register_editor` (`core/hub_editors.cpp`) | Local launcher discovery, per-version registrations and optional Full program locations | Per-build library downloads | Side-by-side editor selection (task 1470, ADR 0033) |
