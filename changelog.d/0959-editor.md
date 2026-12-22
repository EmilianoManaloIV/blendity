## 2026-12-22 (round 959): Review Auto Collider changes before applying

**Asked:** Refit colliders after mesh edits and apply reviewed changes together.

**Changed (task 0959)**
- Advanced previews run on detached meshes. Opt into automatic refit to preview a change again after editing the mesh. Applying the result remains explicit.
- Apply checks the evaluated mesh, prior component, settings and scene compound budget. Checked batch rows share one Undo step. Cancelling, switching scenes and stepping through history discard pending work.
- Legacy compounds stay on the basic editing path. Advanced refit uses saved face associations. Renumbering vertices can break these associations.

**Checked:** Source checks only. See task 0959 for headless checks and pending joined verification.
