## 2026-12-25 (round 1260): Use project settings in the editor

**Asked:** Remember placement choices and simplify modeling controls.

**Changed (task 1260)**
- Read project and local settings separately. Report inaccessible preferences and reject edits when the file changed on disk. Connect the editor state needed by placement and modeling tools.

**Checked:** Four editor translation units passed Clang syntax checks with candidate dependencies. The isolated settings harness passed 28 assertions covering reset, switching projects, bad storage and stale updates. Interactive verification remains open.
