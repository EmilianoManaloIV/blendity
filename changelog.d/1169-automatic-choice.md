## 2026-12-26 (round 1169): Choose transfer formats from image data and destination support

**Asked** Select safe defaults for each texture role and explain incompatible choices.

**Changed**
- Automatic selection uses lossless PNG for byte textures, JPEG for opaque sRGB color when compact transfer is requested, and EXR for floating-point textures where supported.
- An incompatible explicit request returns a reason and offers a compatible format when one is available.

**Checked** The five image rounds passed 159 focused checks in 14 tests on Windows with Clang. Joined editor verification remains open.

<!-- README -->
after: MikuMikuDance characters; **Live Link** to Blender, Unity, Godot and Unreal.
Texture transfer selects a format and resolution for the destination, with compatible alternatives for unsupported choices (round 1169).

<!-- docs/USABILITY.md -->
after: | A painted or procedural texture never reached the engines
| A texture transfer could discard alpha, material channels or lighting precision. (round 1169) | The transfer choice explains the loss and the artist can approve a compatible format. |

<!-- docs/ARCHITECTURE.md -->
after: | `image` | codecs, mipmapped textures
| `image::choose` | Transfer format and size from image role and negotiated capabilities (round 1169) | image |
