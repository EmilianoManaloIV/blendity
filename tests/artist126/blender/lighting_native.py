# SPDX-License-Identifier: GPL-2.0-or-later
"""Hub background Blender fixture for lighting metadata, file isolation and reopen."""
import json
from pathlib import Path
import sys
from tempfile import TemporaryDirectory

import bpy

here = Path(__file__).resolve().parent
sys.path[:0] = [str(here), str(here.parents[2] / "bridges/blender")]
from lighting_fixture import GROUP, HELLO, PEER, REFLECTION, lighting, material, png
from scene_fixture import MESH, OBJECT, room_glb
from blendity_livelink import apply, photometry, stream


def texture_of(mat):
    return next(node.image for node in mat.node_tree.nodes if node.type == "TEX_IMAGE")


def probe_metadata(applier, obj):
    session = stream.Session(PEER, photometry.LL125_HANDLERS)
    session.dispatch(applier, HELLO, b"")
    original = set(bpy.data.objects.keys())
    for revision, engine, note in ((1, "BLENDER_EEVEE", "bake a local EEVEE Volume"),
                                   (2, "CYCLES", "Cycles path tracing")):
        applier.scene.render.engine = engine
        assert session.dispatch(applier, lighting(GROUP, revision), b"")
        data = json.loads(obj["blendity_probe_group"])
        assert data["positions"] == [[-2, 3, 1], [0, -8, 4]] and note in data["status"]
    assert session.dispatch(applier, lighting(REFLECTION, 3), b"")
    assert json.loads(obj["blendity_probe_reflection"])["projection"] is True
    assert set(bpy.data.objects.keys()) == original

    obj["blendity_override"] = True
    assert not session.dispatch(applier, lighting(dict(type="probe_group", retire=True), 4), b"")
    snapshot = obj["blendity_probe_group"]
    applier.apply(dict(t="sync"))
    assert obj["blendity_probe_group"] == snapshot
    del obj["blendity_override"]
    assert session.dispatch(applier, lighting(dict(type="probe_group", retire=True), 4), b"")
    assert "blendity_probe_group" not in obj
    assert "blendity_probe_reflection" in obj
    assert session.dispatch(applier, lighting(GROUP, 5), b"")
    applier.apply(dict(t="sync"))
    assert "blendity_probe_group" not in obj and "blendity_probe_reflection" not in obj
    applier.apply(OBJECT)
    applier.apply(dict(t="sync_end"))


def file_roundtrip(applier, obj, directory):
    png_path = directory / "source.png"
    red, green = png((255, 0, 0)), png((0, 255, 0))
    png_path.write_bytes(red)
    local = bpy.data.images.load(str(png_path), check_existing=False)
    local.colorspace_settings.name = "sRGB"
    local.use_fake_user = True
    packed_ref = material(101, "Base Map", png_path, texture=8)
    external_ref = material(102, "Normal Map", png_path, non_color=True)
    applier.apply(packed_ref)
    applier.apply(external_ref)
    applier.apply(MESH, room_glb())
    display, data = [texture_of(m) for m in obj.data.materials]
    assert display != data and display != local and data != local
    assert data.colorspace_settings.name == "Non-Color" and local.colorspace_settings.name == "sRGB"
    assert data.packed_file is None and Path(bpy.path.abspath(data.filepath)) == png_path
    applier.apply(external_ref)
    assert texture_of(obj.data.materials[1]) == data

    # A missing external path leaves the working material and node graph usable.
    before = obj.data.materials[0]
    pending = material(101, "Base Map", directory / "missing.png", texture=8, name="Pending")
    applier.apply(pending)
    assert obj.data.materials[0] == before and texture_of(before) == display
    assert before.name == packed_ref["name"] and "unavailable" in applier.status125
    texture = dict(t="texture", key=8, width=1, height=1, non_color=False)
    applier.apply(texture, red)
    old = texture_of(obj.data.materials[0])
    assert old != display and old.packed_file is not None
    local_copy = obj.data.materials[0].copy()
    local_copy.use_fake_user = True
    local_copy_name = local_copy.name

    images_before = set(bpy.data.images.keys())
    try:
        applier.apply(dict(texture, width=2), green)
    except ValueError:
        pass
    else:
        raise AssertionError("accepted a PNG that disagrees with its wire size")
    assert texture_of(obj.data.materials[0]) == old and set(bpy.data.images.keys()) == images_before

    applier.apply(texture, green)
    packed = texture_of(obj.data.materials[0])
    assert packed != old and packed.packed_file is not None
    assert texture_of(local_copy) == old and old.pixels[0] > .9
    assert not Path(bpy.path.abspath(packed.filepath)).exists()
    filename = str(directory / "lighting.blend")
    bpy.ops.wm.save_as_mainfile(filepath=filename)
    bpy.ops.wm.open_mainfile(filepath=filename)
    applier = apply.Applier(bpy.context.scene)
    obj = applier.objects[OBJECT["id"]]
    packed, external = [texture_of(m) for m in obj.data.materials]
    assert packed.packed_file is not None and packed.pixels[1] > .9
    assert not Path(bpy.path.abspath(packed.filepath)).exists()
    assert external.packed_file is None and Path(bpy.path.abspath(external.filepath)) == png_path
    assert external.pixels[0] > .9

    # Rebuild the same materials with empty receiver caches after reopen and
    # reconnect. Their replaced images can be retired without touching a local copy.
    surviving = set(bpy.data.images.keys())
    for _ in range(3):
        applier = apply.Applier(bpy.context.scene)
        packed_name, external_name = packed.name, external.name
        applier.apply(pending)
        assert texture_of(obj.data.materials[0]) == packed
        applier.apply(external_ref)
        applier.apply(texture, green)
        packed, external = [texture_of(m) for m in obj.data.materials]
        assert packed_name not in bpy.data.images and external_name not in bpy.data.images
        assert len(bpy.data.images) == len(surviving)
        assert packed.pixels[1] > .9 and external.pixels[0] > .9
        assert texture_of(bpy.data.materials[local_copy_name]).pixels[0] > .9
    png_path.unlink()
    applier.apply(external_ref)
    assert texture_of(obj.data.materials[1]) == external
    assert "unavailable" in applier.status125


def main():
    applier = apply.Applier(bpy.context.scene)
    applier.apply(OBJECT)
    obj = applier.objects[OBJECT["id"]]
    probe_metadata(applier, obj)
    with TemporaryDirectory(prefix="blendity-1211-") as directory:
        file_roundtrip(applier, obj, Path(directory))
    print("1211 Blender lighting and files passed")


main()
