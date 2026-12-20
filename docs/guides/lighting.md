# Lighting in Blendity

This guide is now part of the manual: see [Lighting and rendering](../MANUAL.md#7-lighting-and-rendering) - baked,
mixed and realtime light, Preview Lighting, Realtime GI, the GPU, and the settings that matter.

In the editor: the Learn tab's *Baked and Realtime Lighting* lesson.

## Checking a glowing panel

Set the material's **Emission** color and **Emission Strength**, then assign a color image to **Emission Map**. A color image is decoded to linear RGB. Non-Color uses the channel values directly. Each channel multiplies the emission color and strength before display. Black pixels send no emission. Unlit materials also send their base color.

To check light falling on a surface, start with a dark world and a neutral floor. Enable **Contribute GI** for both objects and **Baked Global Illumination**. Use **Preview Lighting** while editing and **Generate Lighting** for saved maps. Moving the panel, changing its size or covering it with a wall should affect the floor. Doubling strength doubles its contribution before exposure and tone mapping. A Unity material can exclude emission from baked GI.

A bright surface in a raster view alone does not imply it illuminates its neighbors. Preview Lighting refines a temporary bake. The directional light bounce in Realtime GI uses another approximation. The path tracer samples luminous surfaces directly and combines that estimate with paths that hit them. See [the numeric checks](../tasks/0873-emission.md).
