## 2026-12-27 (round 1447): Back up the Unity scene before overriding lightmaps

**Asked:** Explain the scope of automatic lightmap replacement and the limits of turning it off.

**Changed (task 1447)**
- The 1.2.5 notes and Live Link guide warn that incoming bakes can detach lighting from unlinked objects too, even on reconnect. Turning the option off does not restore previous lighting.

**Checked:** Compared the warning with the Unity confirmation dialog and receiver README.
