## 2026-12-20 (round 901): Check Play collision and recovery under load

**Asked:** Check large rigid body scenes, fitted passages and stairs, and a minute of impact recovery.

**Changed (task 0901)**
- Play reads dynamic body position and rotation together. A valid explicit collider avoids collecting unused hull points.
- Added Jolt checks for 2,000 and 5,000 bodies, doorway clearance, capsule hops up and down straight, L and U stairs, and joint limits after an impact. The hops use test velocities and do not exercise controller input.

**Checked:** Full Windows passed 7368 physics assertions. Joined benchmarks remain open.
