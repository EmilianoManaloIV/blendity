## 2026-12-25 (round 1228): Shared Inspector component rules

**Asked:** Define required dependencies for component additions and keep optional components explicit.

**Changed**
- Added registry-backed compatibility queries and application for Add Component, copying, and presets. A refusal leaves the target untouched and explains the unavailable type, lock, duplicate, missing dependency, or conflict.
- Kept mesh rendering dependencies, supported Blockout and light modifier stacks, and explicit physics shape choices. Presets check every part before installing any.

**Checked:** Windows Clang C++17 syntax for the rules and component tests. Joined editor and unit runs remain pending.

<!-- docs/ARCHITECTURE.md -->
after: | `draw_inspector` | Component editing
| `artist126::components` | Registry-backed Add, Paste and preset rules on GameObject, with editor-owned locks and Undo | `src/editor/artist126/components/a126_components_rules.cpp` | Inspector |
