# 1306: Inspect Unity room containers safely

- **Status:** integration
- **Authorization:** 097 real room acceptance
- **Requirements:** Unity can represent missing components as null-like native objects. Inspect non-rendering parents without dereferencing absent filters. Retain all expected renderer and mesh checks.
- **Decisions:** Use Unity native existence tests.
- **Implementation:** Hub
- **PR:** Pending

Reproduced a MissingComponentException for Room Shell in trial C at RoomProbe.cs line 177. Repeat the actual graphics run on a separate scratch copy.
