## 2026-12-31 (round 1666): Verify the saved atlas after backup recovery

**Checked** A paired client now verifies all 200 changed walls and the original owner's level of detail before accepting one lightmap atlas. The receiver decodes the page, checks corner UVs and waits through 24 quiet frames after acknowledgement. Full and Lite each passed 1,868 checks in the isolated regression.
