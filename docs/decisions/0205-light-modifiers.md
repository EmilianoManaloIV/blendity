# 0205: Evaluate light placements at native light collection

- **Status:** approved for the assigned scope
- **Date:** 2026-12-22
- **Requirements:** R-05, R-11

## Context
A Light has no mesh to duplicate or deform. Creating live GameObjects per copy would change identity, history, selection and file semantics.

## Decision
On a Light without MeshFilter or Blockout piece, interpret existing Array, Mirror and Curve modifiers as ordered operations on local emitter poses. One local unit supplies the relative offset basis for point-like emitters. In radial mode the offset gives the first spoke. Evaluate path frames from the existing Curve sampler. Apply the owner placement once. Use source light settings on each placement. The first emitter retains its source bake ID. Additional emitters use high-bit bake keys derived from the source and a ten-bit ordinal, so Mixed shadowmask channels and overflow remain independent. Ordinary owners use blocks with a binary 10 prefix. Oversized owners and blocks occupied by loaded IDs use a separate binary 11 prefix. Reserve entire blocks in sorted owner order, skipping every authored ID, so a displaced emitter cannot consume another light's slot. Live Link excludes these generated keys. Limit each evaluation to 1000 lights per source including the original, matching the Array count limit. Viewport and render flags remain independent.

## Consequences
Scene files and Undo already carry these components. No extra hierarchy objects or serialized component types are introduced. Final rendering and bakes gather placements on the scene thread before dispatch. Source-only export, Live Link and the world sky still read the authored Light. Unsupported mesh modifiers do not affect light placement. The editor retains the owner as the selection and transform target.
