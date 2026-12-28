# SPDX-License-Identifier: GPL-2.0-or-later
"""Run with factory startup, background and -- CYCLES or -- BLENDER_EEVEE."""
from contextlib import ExitStack
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from probes import pairs


def refusal(call):
    try:
        call()
    except ValueError as error:
        return str(error)
    raise RuntimeError("receiver accepted a negative control")


def inspect(lightmaps):
    data = dict(pairs())

    def decode(name, stale=False):
        binding = data[name + ".bab"]
        expected = bytearray(binding)
        if stale:
            expected[28] = 14
        return lightmaps.decode(data[name + ".bap"], binding, bytes(expected))

    preview = decode("Room")
    if preview.direct or preview.rgba.tolist() != [[[2, 0, 0, 1]], [[0, 1, 0, 1]]]:
        raise RuntimeError("unexpected linear pixels")
    return preview, [refusal(lambda: decode("Room", True)), refusal(lambda: decode("Direction")),
                     refusal(lambda: decode("Mask"))]


def main():
    import bpy
    sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "bridges/blender"))
    from blendity_livelink import lightmaps, native_bake
    if bpy.data.filepath or not bpy.app.background:
        raise RuntimeError("use an unsaved background factory scene")
    context = bpy.context
    context.scene.render.engine = sys.argv[sys.argv.index("--") + 1]
    profile = {"CYCLES": "Cycles", "BLENDER_EEVEE": "EEVEE",
               "BLENDER_EEVEE_NEXT": "EEVEE"}[context.scene.render.engine]
    bpy.ops.mesh.primitive_plane_add()
    obj = context.object
    uv = obj.data.uv_layers.active.name
    preview, rejected = inspect(lightmaps)
    material = lightmaps.preview_material(obj, preview, uv)
    image = next(n.image for n in material.node_tree.nodes if n.type == "TEX_IMAGE")
    if not image.packed_file or list(image.pixels) != [2, 0, 0, 1, 0, 1, 0, 1]:
        raise RuntimeError("missing packed preview")
    with ExitStack() as stack:
        reason = refusal(lambda: native_bake._stage(stack, context, obj, 16, "Missing1131"))
        staged, override = native_bake._stage(stack, context, obj, 16, uv)
        if override["object"] == obj or override["scene"].render.engine != "CYCLES":
            raise RuntimeError("target not isolated")
    bpy.data.images.remove(staged)
    print("|".join(["BAKE1131", "Blender/" + profile, "cycles-stage", reason, "preview", *rejected]))


if __name__ == "__main__":
    main()
