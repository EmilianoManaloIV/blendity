## 2026-12-31 (round 1699): Pack VRC Light Volumes after transfer

**Fixed** Live Link now asks VRC Light Volumes 3.0.1 to pack the scene atlas after receiving a changed Blendity bake. Reconnecting also restores a missing atlas from the existing textures.

**Checked** Added SDK checks for coalescing, manager ownership, atlas startup and reconnects. Verified automatic red and blue shading on a non-static curved mesh in Unity with the direct light disabled.

<!-- README -->
after: Unity Live Link applies completed Blendity lightmaps
Transfer VRC Light Volumes to a saved Unity scene and use a compatible material to shade moving objects. Live Link queues atlas packing after each changed bake (round 1699).

<!-- docs/USABILITY.md -->
append:
| Unity received the three baked textures but moving objects stayed unlit until the artist packed the atlas. (round 1699) | Fixed | Live Link requests packing on changed bakes and missing atlases. |
