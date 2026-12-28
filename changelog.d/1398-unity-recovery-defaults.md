## 2026-12-26 (round 1398): Keep built-in Unity scripts from blocking mesh recovery

**Asked:** Investigate why Unity refused recovery for an unused generated mesh.

**Fixed (task 1398)**
- Continue checking for mesh references when Unity marks a hidden built-in editor script dirty. Dirty project assets and unidentified persistent objects still block recovery.

**Checked:** Offline receiver and diagnostic scans, paired tests, bundle checks and both Unity reference builds passed. Native recovery awaits a fresh Hub trial.
