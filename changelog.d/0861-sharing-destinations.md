## 2026-12-20 (round 861): Check the sharing destination

**Asked:** Show which project, peer or branch receives changes and which files are affected.

**Changed (task 0861, ADRs 0168, 0169 and 0181)**
- Live Link identifies the local scene and connected bridges. Network and Collaboration explain filtered or offline access before sharing.
- Version Control shows the branch next to the project. Commit review lists staged versions, including renames. Push sends committed history. Leaving GitHub dismisses the pending review.

**Checked:** Task 0861 identifies the isolated repository, local bridge and two-editor tests.

<!-- README -->
after:   Project Git tracks staged
  Review staged paths before committing. A separate push sends committed history to the displayed remote.

<!-- docs/USABILITY.md -->
after: | Getting a scene into Blender or Unity meant
| Live output, shared edits and Git publication have different destinations. | Live Link names the scene and local bridges, Network shows the project and access, and Version Control separates a staged-file review from a push (task 0861). |
