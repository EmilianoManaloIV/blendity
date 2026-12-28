## 2026-12-27 (round 1456): Isolate Unity replay lightmaps

**Fixed (task 1456)**
- Unity replay tests now restore the original lightmaps and lighting mode after closing each scratch scene. Atlas Undo no longer leaves pages behind for the next chart test.

**Checked:** The Unity 2022.3 Built-in scratch comparison passed bulk material, atlas Undo, chart and directional lighting checks with the isolated fixture.
