## 2026-12-22 (round 959): Review Auto Collider changes before applying

**Asked:** Refit colliders after mesh edits and apply reviewed changes together.

**Changed (task 0959)**
- Advanced previews run on detached meshes. Opt into automatic refit to preview a change again after editing the mesh. Applying the result remains explicit.
- Apply checks the evaluated mesh, prior component, settings and scene compound budget. Checked batch rows share one Undo step. Cancelling, switching scenes and stepping through history discard pending work.
- Legacy compounds stay on the basic editing path. Advanced refit uses saved face associations. Renumbering vertices can break these associations.
- Choose Moving Objects with an enabled dynamic or kinematic Rigidbody. Moving parts must be solid and share collision filters. Apply checks the body again for every selected owner.
- Standard Play has no named physics materials. Apply refuses unresolved references and leaves saved data unchanged. Clear Material explicitly to inherit the body defaults.
- Open Route clearance in the Inspector during an advanced preview. Check a supported world-space segment against the preview or require it until Apply. This does not test ground support or Play.
- Protect multiple empty boxes in local coordinates or select an evaluated face number to exclude its entire independent closed shell. Clearance shows protected and excluded edges. Coverage, excess and overlap markers show sampled locations only.

- Undo and Redo restore exact collision parts. A different edit after Undo allocates new part IDs above those already committed for that object in the open scene.

- Advanced previews use both missed and excess distance limits in metres. Changing either limit invalidates the preview before Apply.

**Checked:** Source and syntax checks only. See task 0959 for headless checks and pending joined verification.
