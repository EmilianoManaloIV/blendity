## 2026-12-21 (round 0966): Auto Collider native build coverage

**Asked:** Include Auto Collider modules and keep their checks individually selectable as tasks arrive.

**Changed (task 0966)**
- Added native module discovery to the Windows, Unix and CMake builds. Each available Auto Collider suite has an ac123_ group. Sanitizer shard 6 includes each available group once. The session stress section runs with --only ac123 when installed.

**Checked:** Script and registration checks are recorded in the task. Joined native verification remains with the Hub.
