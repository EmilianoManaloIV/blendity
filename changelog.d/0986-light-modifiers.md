## 2026-12-22 (round 986): Arrange lights in rows, rings and along curves

**Asked** Use Array and path modifiers directly on lights.

**Changed (task 0986, ADR 0205)**
- Light objects support Array, Curve and Mirror. Combine Fit Curve with a Curve modifier for a path that fills as it grows.
- Scene and Game reuse a single lighting walk when the light modifiers have matching visibility.
- Separate Scene and render visibility controls apply to emitter placement. Native lighting bakes track each placement. Live Link and exported objects retain the authored light.

**Checks** Offline regressions cover Inspector actions, Undo, placement, cache dependencies, mixed bake channels, persistence and growth limits.

<!-- README -->
after:   [Check a glowing panel](docs/guides/lighting.md#checking-a-glowing-panel)
  [Arrange lights with modifiers](docs/guides/lighting.md#arrange-lights-with-modifiers) in rows, rings or along a path.

<!-- docs/ARCHITECTURE.md -->
after: | Components (`MeshFilter`, `MeshRenderer`, `Light`, `Camera`, `Rigidbody`
| `append_render_lights` in `editor/render_view.cpp` | Local Array, Curve and Mirror poses for each light, evaluated before native render and bake dispatch (ADR 0205) | Array and Curve placement | One authored Light per source |
