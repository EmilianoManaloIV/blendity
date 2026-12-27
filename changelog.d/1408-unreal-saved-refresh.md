## 2026-12-26 (round 1408): Refresh a saved Unreal mesh in place

**Asked:** Keep the saved wall and its manual attachments when the linked geometry changes.

**Changed (task 1408)** Select the current preview and stage a higher revision with the same Blendity.Mesh.Copy options. Choose Refresh saved mesh to switch only the matching saved instance to the new mesh and collision. Save the level after checking the result. Refresh requires the same open level and unchanged generated asset. Reopening the level ends refresh authority. Copy still refuses duplicate owners.

**Checked:** CPU identity, revision and compound source controls. The disposable editor test covers shared owners, collision, attachment, Undo and reload. Native execution and the joined wall trial remain pending.
