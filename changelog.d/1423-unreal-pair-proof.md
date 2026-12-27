## 2026-12-26 (round 1423): Keep saved Unreal mesh refresh within its project and branch

**Asked:** Prevent another paired workspace from refreshing a saved actor with the same scene and owner IDs.

**Fixed (task 1423)** Refresh now requires the original validated project, branch and scene. Reconnecting to that same pair still works while the saved owner remains loaded. Paired and legacy copies cannot authorize each other's updates.

**Checked:** CPU identity and source controls. The disposable SavedPair1423 editor test covers changing the current level, replacing the receiver and refusing a different project or branch before saving a package. Native execution remains with the Hub.
