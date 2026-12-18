## 2026-12-18 (round 830): Bend Blockout pieces along a Curve

**Asked:** Let Blockout objects follow curves as a modifier.

**Changed (task 0830, ADR 0177)**
- Choose Curve under Deform on a piece and pick a Curve object. The modifier bends existing vertices in stack order. For solids, Array with Fit Curve above it can place a row along the same path.
- The worker samples a detached path in piece space. An unusable reference reports a failure and keeps the last valid mesh.
- Mesh pieces retain vertex group weights when the stack runs. On doors and windows, Curve bends the cutter about the opening origin before repeats. The separate frame and leaf keep their own transforms.

**Checked:** Six groups passed on Windows with and without libraries and on Linux. Quick stress built 160 piece cases and 30 opening cases with zero problems. Piece overlaps held at two without libraries and four with libraries. Opening overlaps stayed at zero. The modifiers_ngon sweep reported zero problems in 7,902 operations.

<!-- README -->
after: stairs, arches and columns
  Bend individual Blockout pieces along a path with the Curve modifier.

<!-- docs/USABILITY.md -->
after: | One column or arch of a Blockout could not be bevelled
| Array could count copies along a path but a Blockout piece could not follow its bends | fixed (round 830): choose Deform > Curve on the piece and set Object to the path |

<!-- docs/ARCHITECTURE.md -->
after: | `blockout_opening_placements()`, `blockout_opening_copies()`
| `curve_deform_path()`, `deform_along_curve()` | `src/scene/curve.cpp`, `src/scene/blockout_piece_stack.cpp` | Shared mesh and piece bending, with detached inputs sampled on worker cache misses (ADR 0177) |
