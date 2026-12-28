## 2026-12-22 (round 1115): Blender Live Link resumes after Edit Mode

**Changed (task 1115)**
- Blender pauses incoming updates during editing and resumes in Object Mode. Reopening a file reconnects to its own mirror, keeping unrelated collections separate.
- The receiver advertises installed handlers, validates sessions and reassembles bounded transfers. Older senders keep their existing message format.

**Checked** 13 Python CPU tests, including legacy replay and simulated scene changes. Blender runtime checks remain with the Hub.

<!-- README -->
after: MikuMikuDance characters; **Live Link** to Blender, Unity, Godot and Unreal.
  Blender pauses Live Link updates until Object Mode and keeps each scene's mirror separate.
