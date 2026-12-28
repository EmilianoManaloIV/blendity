## 2026-12-22 (round 1066): Light and probe conventions

**Asked:** Make orientation, physical intensity and captured probe status reproducible across Live Link receivers.

**Added (task 1066, ADR 0214)**
- Validate light and probe descriptors and calculate ideal on-axis lux with explicit unit assumptions.

**Checked:** CPU fixture arithmetic. Native tests and receiver checks await Hub integration.

<!-- docs/ARCHITECTURE.md -->
after: | `render/shading.*` |
| `scene/ll125/ll125_radiometry.*` | Light and probe validation and axial lux references (ADR 0214) | Light data | Light and probe components |
