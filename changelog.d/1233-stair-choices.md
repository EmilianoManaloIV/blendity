## 2026-12-25 (round 1233): Stair collision choices

**Asked:** Choose stair collision per object and keep level landings.

**Added (task 1233, ADR 0242)**

- Choose Automatic, Ramp, Individual Steps, Hybrid or Mesh in Auto Colliders. Automatic accepts a ramp when it passes the fitting and clearance limits, with individual treads as a fallback.
- Hybrid reports when players and props share one collision shape. Mesh uses the explicit static collider switch.

**Checked:** Focused Windows Clang fitter suite passed 366 checks. The welded staircase in the room fixture produced three parts. Joined editor validation is pending.

<!-- README -->
after: - **Inspect Auto Colliders** in the Scene view
Choose ramp, tread, hybrid or mesh collision for stairs and preserve flat landings (round 1233).

<!-- docs/USABILITY.md -->
after: | A single box closes a doorway.
| Stair collision needs a smooth incline or separate treads. | Choose a Stair shape under the Stairs preset. Mesh uses a separate switch. Check the status for a shared Hybrid fallback. |

<!-- docs/ARCHITECTURE.md -->
after: `scene/ac123/fit.cpp` compares detached candidates
`editor/artist126/physics/a126_physics_stairs.cpp` validates touching stair box shells and bounds the distance of ramp candidates by clipping the incline at tread boundaries.
