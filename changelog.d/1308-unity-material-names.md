## 2026-12-25 (round 1308): Keep authored material names in Unity

**Asked:** Keep room materials recognizable through repeated Live Link updates.

**Fixed (task 1308)**
- Unity uses the name inside the glTF material when the update omits a top-level name. Later unnamed updates and texture refreshes retain the last authored name for that material.

**Checked:** Nine CPU checks covered name selection and frame preservation. All 14 offline room controls passed. Unity replay and the live room rerun remain with Hub.

<!-- README -->
after: MikuMikuDance characters; **Live Link** to Blender, Unity, Godot and Unreal.
  Unity keeps authored material names across Live Link surface updates.

<!-- docs/USABILITY.md -->
after: | Getting a scene into Blender or Unity meant exporting and importing again after every change.
| Repeated updates replaced material names such as Floor with numbered labels in Unity. | Live Link keeps the authored name when a surface update omits it (round 1308). |
