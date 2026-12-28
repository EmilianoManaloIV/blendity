## 2026-12-22 (round 1101): Unreal Live Link material previews

**Asked:** Show linked surface properties while preserving local material work.

**Changed (task 1101)**
- Generate transient Unreal material instances for compatible glTF factors and linked maps. Read linear occlusion, roughness, metallic and opacity channels, convert tangent normal Y and apply emissive strength, mask or blend alpha and shared UV tiling.
- Keep a locally edited instance on resend. Bake unsupported detail and seam inputs before transfer. Use same-size linear masks up to 16,777,216 texels.

**Checked:** Four CPU reference and graph checks. Unreal automation, reimport and rendered comparison await joined verification.

<!-- README -->
after: Unreal Live Link accepts static Auto Collider sets
Unreal Live Link previews linked PBR maps, emission and alpha on transient material instances (round 1101).
