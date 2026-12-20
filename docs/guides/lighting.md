# Lighting in Blendity

This guide is now part of the manual: see [Lighting and rendering](../MANUAL.md#7-lighting-and-rendering) - baked,
mixed and realtime light, Preview Lighting, Realtime GI, the GPU, and the settings that matter.

In the editor: the Learn tab's *Baked and Realtime Lighting* lesson.

## Checking a glowing panel

Set the material's **Emission** color and **Emission Strength**, then assign a color image to **Emission Map**. A color image is decoded to linear RGB. Non-Color uses the channel values directly. Each channel multiplies the emission color and strength before display. Black pixels send no emission. Unlit materials also send their base color.

To check light falling on a surface, start with a dark world and a neutral floor. Enable **Contribute GI** for both objects and **Baked Global Illumination**. Use **Preview Lighting** while editing and **Generate Lighting** for saved maps. Moving the panel, changing its size or covering it with a wall should affect the floor. Doubling strength doubles its contribution before exposure and tone mapping. A Unity material can exclude emission from baked GI.

A bright surface in a raster view alone does not imply it illuminates its neighbors. Preview Lighting refines a temporary bake. The directional light bounce in Realtime GI uses another approximation. The path tracer samples luminous surfaces directly and combines that estimate with paths that hit them. See [the numeric checks](../tasks/0873-emission.md).

## Reflections

In the object creation menu, open **Light** and choose **Reflection Probe** for a room or **Planar Reflection** for a flat mirror. The new object is selected. Undo and Redo apply to the object and its settings.

### Capture a room

Place the probe where the room should be photographed. Use Box Size and Box Offset to cover the room. Box Projection helps reflections line up with the walls. Adjust Blend Distance near doorways and Importance where boxes overlap. The Inspector shows the capture position and the six stored faces in +X, -X, +Y, -Y, +Z, -Z order.

Enable Baked GI and mark at least one mesh Contribute GI. Outside Play, select one active, enabled probe and choose **Refresh This Probe**. Wait for any current bake first. This traces the selected cube on the CPU and leaves neighboring probes and lightmaps alone. Cancel keeps the previous capture. Save the scene to keep the result. Undo of scene settings does not restore an earlier baked image.

Native captures use 16 to 512 pixels per face. Larger requests stay saved. Realtime mode retains its Unity setting and uses a stored capture here. Custom uses its own cube. Older captures may lack a recorded position. Status compares position, resolution and clipping only. Refresh after changing geometry, materials or lighting even if the settings still match.

### Preview a mirror

Use the supplied flat, opaque XZ surface. Rotate it 90 degrees about X for a wall or reduce **Reflection Strength** for a shiny floor or an opaque still-water surface. Keep the mesh flat. The preview updates with the camera and moving objects. Each deferred Scene or Game view can capture two visible surfaces. Low, Medium and High cap the longest edge at 96, 192 and 384 pixels respectively. Check the Inspector for the last draw in each view. Its memory tooltip covers the capture target alone.

The preview uses CPU deferred drawing. A reflector in the camera bounds can switch that view to CPU even if another object hides the reflector. Your hardware preference stays saved. Captures clip geometry behind the plane and omit other active mirror surfaces to prevent feedback. Skipped surfaces and unsupported paths keep ordinary shading. This preview does not add mirror passes to final renders or Live Link.
