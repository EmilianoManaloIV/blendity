## 2026-12-19 (round 833): Project repository setup and branch graph

**Asked:** Make GitHub project setup easier to find and show how the project's recent commits connect.

**Changed (task 0833, ADR 0180)**
- Repository setup previews a local initialization, optional GitHub origin and suggested project `.gitignore` before confirmation. Existing ignore files are preserved.
- History shows local and fetched branch tips, parent edges and selectable commit details in the Version Control dock.

**Checked:** See task 0833 for focused verification and limitations.

<!-- README -->
after: - **Version Control**
Repository setup previews the project's `.gitignore`, and History shows branch and merge edges with selectable commit details.
