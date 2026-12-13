## 2026-12-04 (round 682): Speed up dense flat-mesh Edit Mode entry

**Asked:** Reduce the first Edit Mode response on a dense flat mesh while preserving selection, shading, overlap feedback and Undo.

**Changed (task 0682)**

- Calculate each face normal once and write it directly to the final corners for full flat meshes without custom normals or retained normal state.

**Checked:** The 500k-face sphere entered Edit Mode 86.88–92.05 ms faster across the two ordinary Linux orders on two cores and 8 GiB. The 50k timings were mixed. Both sizes mapped to exact saved scenes, color, depth, picking IDs and ordered overlap pairs in the separate proof, including the real Tab, face click and Undo sequence.

<!-- docs/PERFORMANCE.md -->
append:
## Round 682: Dense flat-mesh Edit Mode entry

On the two-core, 8 GiB, zero-swap CPU fixture, the 500k-face sphere's command and first frame took 334.53–337.00 ms on stock and 244.95–247.66 ms with direct corner-normal writes. Its first flat mesh build fell from 124.42–130.41 ms to 70.89–71.78 ms. The 50k control's 5.52 ms gain and 3.39 ms slowdown fell within the two stock runs' 11.38 ms spread. See [task 0682](tasks/0682-cold-edit-mode-entry.md) for the paired clocks and exact display, geometry and overlap evidence.
