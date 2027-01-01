# SPDX-License-Identifier: GPL-2.0-or-later
"""One transient View3D overlay without proxy objects or material bindings."""
import bpy
import numpy as np

from . import apply, texture_files


def _redraw():
    for window in bpy.context.window_manager.windows:
        for area in window.screen.areas:
            if area.type == "VIEW_3D":
                area.tag_redraw()


class Overlay:
    handle = route = ready = data = None

    def clear(self):
        if self.handle is not None:
            bpy.types.SpaceView3D.draw_handler_remove(self.handle, "WINDOW")
            _redraw()
        self.handle = self.route = self.ready = self.data = None

    def drop(self, oid, component=None):
        if self.route and self.route[0] == oid and component in (None, self.route[1]):
            self.clear()

    def show(self, target, oid, component, msg, att):
        if len(att) > 16 << 20:
            raise ValueError("Preview too large")
        if component == "mesh":
            if type(msg["verts"]) is not int or msg["verts"] > 1000000 or msg.get("skin"):
                raise ValueError("Unsupported preview mesh")
            md = apply.MeshData(att, msg["verts"])
            apply._validate_mesh_slots(md, target.slots.get(oid))
            edges = md.loops.reshape(-1, 3)[:, [0, 1, 1, 2, 2, 0]].reshape(-1, 2)
            data = apply.to_blender(md.co), edges
            stage = "POST_VIEW"
        else:
            if any(type(msg[k]) is not int or not 0 < msg[k] <= 2048 for k in ("width", "height")):
                raise ValueError("Unsupported preview size")
            images = bpy.data.images
            image = texture_files.packed_texture(images, bpy.app.tempdir, msg, att, msg["key"])
            try:
                pixels = np.empty(len(image.pixels), dtype=np.float32)
                image.pixels.foreach_get(pixels)
                if not np.isfinite(pixels).all():
                    raise ValueError("Non-finite texture preview")
                data = tuple(image.size), pixels
            finally:
                images.remove(image)
            stage = "POST_PIXEL"
        self.clear()
        self.data = data
        self.route = (oid, component)
        self.handle = bpy.types.SpaceView3D.draw_handler_add(self.draw, (target,), "WINDOW", stage)
        _redraw()

    def draw(self, target):
        import gpu
        from gpu_extras.batch import batch_for_shader
        if not self.route or bpy.context.scene != target.scene:
            return
        oid, component = self.route
        obj = target.objects.get(oid)
        try:
            if obj is None or not obj.visible_get():
                return
        except ReferenceError:
            return
        first, second = self.data
        if component == "mesh":
            if not self.ready:
                shader = gpu.shader.from_builtin("UNIFORM_COLOR")
                self.ready = shader, batch_for_shader(shader, "LINES", {"pos": first}, indices=second)
            shader, batch = self.ready
            with gpu.matrix.push_pop():
                gpu.matrix.multiply_matrix(obj.matrix_world)
                shader.bind()
                shader.uniform_float("color", (0.1, 0.85, 1.0, 1.0))
                batch.draw(shader)
        else:
            from gpu_extras.presets import draw_texture_2d
            if self.ready is None:
                buf = gpu.types.Buffer("FLOAT", len(second), second)
                self.ready = gpu.types.GPUTexture(first, format="RGBA32F", data=buf)
            scale = 144 / max(first)
            draw_texture_2d(self.ready, (24, 48), first[0] * scale, first[1] * scale)
