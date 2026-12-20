# Procedural finishes

Open **Textures > New** and choose a theme. Each finish creates an editable texture in Assets/Textures. Select the first layer to change the pattern. The second layer adds fine Noise. Lower its opacity to soften the grain.

| Theme | Preset | First adjustment to try |
| --- | --- | --- |
| Architecture | Kiln Brick | Lower Color Jitter for more evenly fired red bricks. |
| Architecture | Glazed Subway | Increase Mortar to widen the pale joints between the green tiles. |
| Metal & Fabric | Awning Canvas | Change Bands to fit more blue and cream stripes across the cloth. |
| Metal & Fabric | Ripple Silk | Lower Distortion to straighten the diagonal purple waves. |
| Stone | Basalt | Reduce Scale for larger patches of dark stone. |
| Stone | Rose Quartz | Turn off Turbulence for softer pink veins. |

Live Shading evaluates the layers as you move close enough to see individual texels. Smooth Noise reuses the integer corner calculations shared by nearby samples. It still evaluates each point and its normal separately. For a cheaper preview you can turn off Live Shading and use the baked image, which can look softer at close range.

See [task 0842](../tasks/0842-procedural-finishes.md) for measurements and [ADR 0188](../decisions/0188-procedural-finishes.md) for the sampling decision.
