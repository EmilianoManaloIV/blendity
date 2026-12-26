# SPDX-License-Identifier: GPL-2.0-or-later
"""Exact room packets shared by the CPU and native Blender tests."""
import json
import struct

import numpy as np

OBJECT = dict(t="object", kind="mesh", id=17, name="Test Room", parent=0,
              materials=[101, 102], position=[0, 0, 0], rotation=[0, 0, 0, 1], scale=[1, 1, 1])
MESH = dict(t="mesh", id=17, verts=6, topology="room")
UV0 = [[0, 0], [1, 0], [1, 1], [.25, .5], [.75, 1], [0, 1]]
UV1 = [[.125, .25], [.375, .25], [.375, .5], [.625, .25], [.875, .5], [.625, .5]]
CO = [[0, 0, 0], [1, 0, 0], [1, 1, 0], [0, 1, 0], [0, 0, 0], [0, 0, 0]]


def revision_header(op):
    component, asset = ("root", "") if op in ("delete", "restore") else ("mesh", "mesh1")
    return dict(type="revision126", project="p1", branch="b1", scene="s1", object=str(OBJECT["id"]),
                component=component, asset=asset, revision="42", op=op)


def room_glb(x=0, failure=None, uv2=True, rig=False, slots=(0, 1)):
    views, accessors, primitives = [], [], []
    binary = bytearray()

    def add(values, kind, component=5126):
        data = np.asarray(values, dtype="<f4" if component == 5126 else "<u4").tobytes()
        views.append(dict(buffer=0, byteOffset=len(binary), byteLength=len(data)))
        accessors.append(dict(bufferView=len(views) - 1, componentType=component, count=len(values), type=kind))
        binary.extend(data)
        return len(accessors) - 1

    points = [list(p) for p in CO]
    points[0][0] = np.nan if failure == "position" else x
    for slot, ids in enumerate(([0, 1, 2], [0, 2, 3])):
        start = 3 * slot
        uv = [list(row) for row in UV0[start:start + 3]]
        if failure == "uv":
            uv[0][1] = np.nan
        attributes = dict(POSITION=add([points[v] for v in ids], "VEC3"), _VERT=add(ids, "SCALAR"),
                          TEXCOORD_0=add(uv, "VEC2"), NORMAL=add([[0, 0, 1]] * 3, "VEC3"))
        if uv2:
            attributes["TEXCOORD_1"] = add(UV1[start:start + 3], "VEC2")
        indices = add([0, 1, 3 if failure == "index" else 2], "SCALAR", 5125)
        wire_slot = {"slot": -1, "missing_slot": 9}.get(failure, slots[slot])
        primitive = dict(attributes=attributes, indices=indices, extras=dict(slot=wire_slot))
        if rig and failure != "missing_joints":
            index = 7 if failure == "invalid_joint" else 0
            attributes["JOINTS_0"] = add([[index, 0, 0, 0]] * 3, "VEC4", 5125)
            weight = 2 if failure == "invalid_weight" else 1
            attributes["WEIGHTS_0"] = add([[weight, 0, 0, 0]] * 3, "VEC4")
        if rig and failure != "missing_shapes":
            primitive["targets"] = [dict(POSITION=add([[0, 0, .125]] * 3, "VEC3"))]
        primitives.append(primitive)
    doc = dict(asset=dict(version="2.0"), buffers=[dict(byteLength=len(binary))],
               meshes=[dict(primitives=primitives)], accessors=accessors, bufferViews=views)
    if rig and failure != "missing_binds":
        bind = np.zeros((4, 4)) if failure == "singular_bind" else np.eye(4)
        doc["skins"] = [dict(inverseBindMatrices=add([bind.ravel()], "MAT4"))]
        doc["buffers"][0]["byteLength"] = len(binary)
    header = json.dumps(doc).encode()
    header += b" " * (-len(header) % 4)
    return (struct.pack("<4s4I", b"glTF", 2, 28 + len(header) + len(binary), len(header), 0x4E4F534A)
            + header + struct.pack("<II", len(binary), 0x004E4942) + binary)


def deform(x):
    points = np.asarray(CO, dtype="<f4")
    points[0, 0] = x
    return dict(MESH, t="deform"), points.tobytes()
