## 2026-12-22 (round 982): Check two rooms and the way outside

**Asked** Verify that explicit wall collision leaves doorways open after a scene reload.

**Added** The physics regression crosses the shared opening and exterior exit, returns to the back wall, and checks both jambs. A separate floor still supports a falling object when the wall compound is disabled.

**Verification** Run the physics group with Jolt and with the dependency-free solver. Only Jolt checks the full capsule.
