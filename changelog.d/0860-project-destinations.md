## 2026-12-20 (round 860): Project destinations and replacement checks

**Asked:** Keep unsaved work, recovery copies and exported models separate across projects.

**Changed (task 0860)**
- If the project's entry scene is missing, the Hub shows the lost path and starts with an unsaved scene. Restore the file and reopen the project to resume.
- The built-in Save As dialog shows the destination. Click Replace to update an existing scene. Clicking Cancel with the name field focused no longer submits the save.
- Cancelling a dialog allows an immediate retry, including recovery, export review and import preview.
- Check the destination in Import Preview and review replacement risks for exported model files, including OBJ materials and glTF binary files. Project separates missing folders from empty searches.

**Checked:** Four editor fixtures cover separate project roots, reopening, Save As, recovery and model exchange. The export fixture clicks Write Files by label and checks both model and material files. See task 0860 for execution status.

<!-- README -->
after:   On two-core systems, heavy automatic overlap checks after large edits wait briefly for the geometry to settle (round 669).
  [Review scene destinations and model files](docs/guides/projects.md#check-a-destination) before replacing them.

<!-- docs/USABILITY.md -->
after: | Four colour signals for two tab states
| Clicking Cancel could submit a name in the built-in Save As dialog. | Only Save or Enter submits the name. Replacing an existing scene requires a separate Replace click (task 0860). |
