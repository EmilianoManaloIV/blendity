## 2026-12-25 (round 1272): Count registered volume and artist tests in the coverage map

**Asked:** Investigate missing coverage for Volume Groups and Apply to Compatible.

**Fixed (task 1272, ADR 0166)**
- Include the volume and artist test sources selected by the native build scripts. Keep tests with matching titles in separate files distinct.
- Keep literal workspace buttons in the widget inventory and test Lighting's Open Render action by keyboard.

**Checked:** Ten isolated CLI tests, six layout source checks and a Clang syntax check passed. The repository audit found all 401 required entries covered and exactly the existing 169 widget gaps. The native keyboard test awaits the joined build.
