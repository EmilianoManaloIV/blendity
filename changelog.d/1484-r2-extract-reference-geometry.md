## 2026-12-28 (round 1484): Extract evaluated reference surfaces

**Asked:** Preserve nested placement and shape without importing engine components or appearance.

**Added (task 1484)**
- Read evaluated local triangle surfaces and their full affine world matrices. Build a fresh mesh with default shading and reject invalid replacements before scene application.

**Checked:** Static fixture and contract checks only. Windows, Linux and editor stress await the joined Hub run.

<!-- docs/ARCHITECTURE.md -->
after: | `Snapshot`, `read_snapshot`
| `reference_geometry::read_world`, `reference_geometry::extract` (`scene/reference_geometry.*`) | Read an evaluated surface and its R1 placement without copying source components | Native evaluated mesh | Local triangles and affine world matrix (task 1484) |
