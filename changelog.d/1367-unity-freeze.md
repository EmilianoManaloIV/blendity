## 2026-12-26 (round 1367): Guard diagnostic Unity Mansion captures

**Asked:** Bind both frozen Mansion shots to the same live Unity application session.

**Changed (task 1367)**
- An opt-in batch receiver checks the applied camera, meshes, surfaces, light and lightmap bindings. It gates each save on a matching capture request and releases the freeze on acknowledgement or abort.

**Checked:** CPU transaction fixtures cover both shots and invalid controls. Joined live URP captures and release verification remain with the Hub.
