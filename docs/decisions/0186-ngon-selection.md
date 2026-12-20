# 0186: N-gon selection follows the Edit cage

- **Status:** accepted
- **Date:** 2026-12-19
- **Requirements:** R-02, R-03, R-04

## Context
Selected endpoints revealed diagonals in flat regions. Box and ray selection used different membership tests from the cage. This could put seams or sharp marks on invisible edges.

## Decision
Use the cage's connected regions across manifold, same-material, coplanar edges for selection. Use the lowest-index face as the fixed plane. All corners must lie within one millionth of its extent and normals within one degree. Only hide candidate edges inside the resulting groups. Normalize edge selections before taking operator snapshots. Keep native face masks and topology. In N-gon mode mark the visible edges of the selected faces. Offer paired sharp and seam actions alongside independent controls.

## Consequences
Disable N-gon mode to select individual triangles or edit their internal marks. Existing region operations receive all member faces. Commands that operate per native face retain their individual semantics. Render triangulation, UV coordinates and material assignments remain intact.
