## 2026-12-22 (round 988): Blend materials where Blockout pieces touch

**Asked** Keep a crisp edge or soften a material change without rounding a wall.

**Added** A positive material blend distance fades between adjacent opaque standard materials on a shared edge. Width is measured on each side in Blockout metres. The wider setting wins. An explicit zero on a face keeps that edge sharp.

**Limits** Active transitions use CPU material views and native CPU path tracing and can slow navigation. Solid mode and exported or saved baked meshes use discrete materials. Lit and Unlit materials must match. Transparent, Toon and hand-painted surfaces keep sharp edges.

**Architecture** The Blockout worker stores derived contact segments and UV projections on the live mesh. Shading uses this immutable table before lighting. See ADR 0207.
