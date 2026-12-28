## 2026-12-22 (round 1104): Unreal camera capture previews

**Asked:** Capture native lighting profiles with physical camera framing and report unsupported hardware.

**Changed (task 1104)**
- Select one CameraActor outside Play and run `Blendity.Capture UnrealLumen 1920 1080 0 120 1920 840 50 36 0 1 0.2 0.4` for a cinematic crop. Use UnrealStatic or UnrealPath for other profiles. The command takes full dimensions, crop origin and size, focal length and sensor width in mm, manual exposure bias, native fog switch, bloom and vignette. With zero sensor width the lens argument is orthographic width in metres.
- Look under Saved/BlendityCaptures for the preview PNG and settings report. Use `Blendity.CancelCapture` to discard pending output. Path tracing requests a single sample and keeps native bloom and vignette settings. Lighting, filters and output transforms need independent verification before comparison.

**Checked:** CPU fixtures and source guards. Unreal build, framing automation, real images and cancellation remain Hub checks.

<!-- README -->
after: Unreal Live Link accepts static Auto Collider
Unreal editor capture previews use the selected camera pose and an explicit lens and crop (round 1104).

<!-- docs/ARCHITECTURE.md -->
after: | `bridges/unreal/.../BlendityLinkProtocol.cpp`
| `LinkRender.cpp` | Unreal editor console capture on a transient scene view with asynchronous GPU readback and PNG output | UE native rendering | task 1104 |
