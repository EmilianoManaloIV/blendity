## 2026-12-25 (round 1340): Normalize Unity package metadata

**Asked:** Keep the four Live Link packages installable.

**Changed:** Generated Unity sidecars for seven new editor and test files using the package metadata tool. Three unpublished editor scripts now use their path-derived identifiers.

**Checked:** The package check passes and a second run writes zero files. No existing package references used the three replaced identifiers.

<!-- docs/USABILITY.md -->
after: | Live Link took four manual steps each session
| Unity package checks rejected new editor scripts. | The new project and recovery scripts include the metadata expected by the Unity package importer (task 1340). |
