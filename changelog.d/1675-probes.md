## 2026-12-31 (round 1675): Keep reflection probes independent of hidden meshes

**Fixed** A renderer disabled in Blendity could prevent a reflection probe on the same Unity object from receiving its lighting. The Unity bridge now distinguishes authored renderers from invisible trigger helpers.

**Checked** See task 1675 for Unity EditMode and paired sender checks.

<!-- docs/ARCHITECTURE.md -->
append:
Unity uses RendererHiddenByLink for an authored renderer and HiddenHelper for collision-only geometry. See ADR 0253.
