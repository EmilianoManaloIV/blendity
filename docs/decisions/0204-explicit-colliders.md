# 0204: Explicit collision components

- **Status:** accepted through the owner's component instruction on 2026-12-22
- **Date:** 2026-12-22
- **Requirements:** R-09, Q-03
- **Scope:** supersedes the implicit static mesh fallback in ADR 0196. Retains ADR 0202 preview ownership and ADR 0203 transport.

## Context

A visible mesh used to become a Play obstacle even without an authored collider. A missing or disabled compound could therefore leave invisible contacts. The same project could behave differently after transfer.

## Decision

Require an enabled Collider or Compound Collider for object contacts. A Rigidbody supplies motion. A renderer supplies appearance. Neither supplies contact geometry. Explicit Mesh and Convex choices still derive geometry from a mesh. A preview is detached until Apply. Toggling its visibility never enables or disables physics. A trigger must never be interpreted as a solid to approximate unsupported behavior.

Preserve existing single and compound formats and use receiver capabilities when transferring primitives. Retire previously delivered shapes when the owner removes or disables them. Leave unrelated receiver-authored components alone.

## Consequences

For old scenes that relied on implicit contacts, add an explicit collider to the floor, walls and moving objects that should collide. No bulk conversion takes place on load. A visual mesh remains available to modeling, selection and rendering. Engine support for compound contacts varies. See the transfer guide.
