## 2026-12-21 (round 938): Fit rotated collider primitives

**Asked:** Fit primitives to sloped and diagonal samples, including mirrored geometry.

**Changed (task 0938)**
- Added local box, capsule and sphere candidates for Auto Colliders. Box and capsule fitting compares aligned, edge and principal directions with deterministic ties.

**Checked:** Isolated assertions and 300 generated fits plus reversed inputs passed against the 0932 model. Joined suites pending Hub integration.

<!-- ARCHITECTURE -->
| `fit_oriented` (`scene/ac123/oriented.*`) | Fits padded local primitives to sorted points for Auto Colliders | Corner edges and covariance eigenvectors | task 0938 |
