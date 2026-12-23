## 2026-12-22 (round 1096): Unity look previews and camera export

**Asked** Translate linked looks across Unity render pipelines and capture a frame for comparison.

**Changed (task 1096)**
- Preview supported URP and HDRP volume settings independently of native profiles. Restore Scene Lighting pauses look updates and restores reflection intensity. Built-in retains post settings as metadata.
- Export a fixed-resolution display PNG and camera observations from the Camera context menu.

**Checked** Isolated C# checks with Unity 2022.3 and Unity 6 references, paired file recovery and package metadata. Unity runtime, calibration and joined checks pending.

<!-- README -->
append:
### Unity display capture

In Unity use the Camera component menu **Blendity Capture Display PNG** for a 1920 by 1080 frame and adjacent observation JSON. Select a new file. Verify timing, exposure and output settings before comparing. Use **Restore Scene Lighting** on Blendity Look to return to local lighting. Clear **Preserve Local Look** and resync to resume.
