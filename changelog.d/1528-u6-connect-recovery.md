## 2026-12-28 (round 1528): Preview recovery choices in the Hub

**Asked:** Separate project recovery, earlier mesh versions and deleted references.

**Added (task 1528)**
- Inspect loose scenes and their dependencies, choose a destination and restore upgrade backups to a separate folder.
- Review saved mesh revisions before downloading a new file. Choose a restore mode and confirm it in Live Link after pairing the original scene. If another editor is preferred, Recovery explains how to continue there before launching anything. Changed scene files require a fresh selection. A matching engine receipt gates the source update. Deleted references restore into the closed scene after checking the selected copy against the preview. The original recovery file stays intact.

**Checked:** Static API and fragment checks only. Joined builds, UI tests and host transaction wiring remain with the Hub.

<!-- README -->
after: [Project folders and recovery](docs/guides/projects.md)
The Hub separates project recovery, mesh history and deleted references and previews recovery destinations.

<!-- docs/USABILITY.md -->
after: | With AutoPosing on: a Puppet handle dragged, Ctrl+Z
| Choosing a recovery copy could leave its destination unclear. (round 1528) | Recovery shows the revision, size, status and target before the artist confirms a restore or download. |
