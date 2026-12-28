# SPDX-License-Identifier: GPL-2.0-or-later
"""The glTF 2.0 binaries Live Link sends (docs/LIVELINK.md, "mesh"), read with numpy (Blender ships it): the JSON
chunk, the BIN chunk, accessors as arrays. Only what Blendity's exporter writes: tightly packed buffer views."""
import json
import struct

import numpy as np

_TYPES = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
_COUNT = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


def parse(data):
    """(the JSON document, the BIN chunk) of a .glb; ValueError when it isn't one."""
    if len(data) < 12:
        raise ValueError("too short for a glTF binary")
    magic, version, length = struct.unpack_from("<III", data, 0)
    if magic != 0x46546C67 or version != 2 or length != len(data):
        raise ValueError("not a glTF 2.0 binary")
    doc, binc, off = None, b"", 12
    while off + 8 <= length:
        size, kind = struct.unpack_from("<II", data, off)
        off += 8
        if off + size > length:
            raise ValueError("truncated glTF chunk")
        chunk = data[off:off + size]
        off += size
        if kind == 0x4E4F534A:
            doc = json.loads(chunk.decode("utf-8"))
        elif kind == 0x004E4942:
            binc = chunk
    if doc is None or off != length:
        raise ValueError("missing glTF JSON or incomplete chunk header")
    return doc, binc


def accessor(doc, binc, index):
    """Accessor `index` as an array: shape (count,) for SCALAR, (count, n) otherwise."""
    if type(index) is not int or not 0 <= index < len(doc["accessors"]):
        raise ValueError("invalid accessor index")
    a = doc["accessors"][index]
    if type(a.get("bufferView")) is not int or not 0 <= a["bufferView"] < len(doc["bufferViews"]):
        raise ValueError("invalid buffer view index")
    view = doc["bufferViews"][a["bufferView"]]
    dtype = np.dtype(_TYPES[a["componentType"]]).newbyteorder("<")
    n = _COUNT[a["type"]]
    stride = view.get("byteStride", 0)
    if stride and stride != dtype.itemsize * n:
        raise ValueError("interleaved buffer views aren't something Blendity writes")
    base, offset = view.get("byteOffset", 0), a.get("byteOffset", 0)
    size = view["byteLength"]
    if (any(type(i) is not int or i < 0 for i in (base, offset, size, a["count"]))
            or base + size > len(binc) or offset + a["count"] * n * dtype.itemsize > size
            or view.get("buffer", 0) != 0 or "sparse" in a or a.get("normalized")):
        raise ValueError("unsupported or out-of-bounds accessor")
    start = base + offset
    arr = np.frombuffer(binc, dtype=dtype, count=a["count"] * n, offset=start)
    return arr.reshape(a["count"], n) if n > 1 else arr


def _floats(array, shape, label):
    if array.dtype != np.dtype("<f4") or array.shape != shape or not np.isfinite(array).all():
        raise ValueError("invalid " + label)
    return array


class MeshData:
    """A Live Link mesh as Blender wants it: the mesh's own vertices (each binary vertex folded back onto its _VERT),
    triangles as loops, per-loop UVs and normals, a material slot per triangle. Still in glTF's axes."""

    def __init__(self, data, verts):
        if type(verts) is not int or not 0 <= verts <= np.iinfo(np.int32).max:
            raise ValueError("invalid mesh vertex count")
        doc, binc = parse(data)
        self.co = np.zeros((verts, 3), np.float32)
        self.joints, self.weights, self.targets = None, None, []
        self.rig_layout = []
        loops, uvs, normals, slots = [], [], [], []
        primitives = doc["meshes"][0]["primitives"]
        uv2 = []
        for prim in primitives:
            at = prim["attributes"]
            idx = accessor(doc, binc, prim["indices"])
            if prim.get("mode", 4) != 4 or idx.ndim != 1 or idx.dtype.kind != "u" or len(idx) % 3:
                raise ValueError("expected indexed triangles")
            pos = accessor(doc, binc, at["POSITION"])
            _floats(pos, (len(pos), 3), "triangle positions")
            if len(idx) and idx.max() >= len(pos):
                raise ValueError("invalid triangle indices")
            raw = accessor(doc, binc, at["_VERT"]) if "_VERT" in at else np.arange(len(pos))
            if raw.shape != (len(pos),) or not np.isfinite(raw).all():
                raise ValueError("invalid vertex mapping")
            vid = raw.astype(np.int64)
            if not np.array_equal(raw, vid) or (len(vid) and (vid.min() < 0 or vid.max() >= verts)):
                raise ValueError("a _VERT past the mesh's vertex count")
            self.co[vid] = pos
            self._skin_and_targets(doc, binc, at, prim, vid, verts)
            if len(idx):
                self.rig_layout.append(("JOINTS_0" in at and "WEIGHTS_0" in at, len(prim.get("targets", []))))
            loops.append(vid[idx])
            uv = accessor(doc, binc, at["TEXCOORD_0"]) if "TEXCOORD_0" in at else np.zeros((len(pos), 2), np.float32)
            uvs.append(_floats(uv, (len(pos), 2), "corner UVs")[idx])
            if "TEXCOORD_1" in at:
                second = accessor(doc, binc, at["TEXCOORD_1"])
                uv2.append(_floats(second, (len(pos), 2), "lightmap coordinates")[idx])
            nrm = accessor(doc, binc, at["NORMAL"]) if "NORMAL" in at else np.zeros((len(pos), 3), np.float32)
            normals.append(_floats(nrm, (len(pos), 3), "corner normals")[idx])
            slot = prim.get("extras", {}).get("slot", 0)
            if type(slot) is not int or not 0 <= slot <= np.iinfo(np.int32).max:
                raise ValueError("invalid material slot")
            slots.append(np.full(len(idx) // 3, slot, np.int32))
        cat = lambda parts, shape: np.concatenate(parts) if parts else np.zeros(shape)
        self.loops = cat(loops, (0,)).astype(np.int32)
        self.uv = cat(uvs, (0, 2)).astype(np.float32)
        self.normals = cat(normals, (0, 3)).astype(np.float32)
        self.slots = cat(slots, (0,)).astype(np.int32)
        if uv2 and len(uv2) != len(primitives):
            raise ValueError("partial lightmap coordinates")
        self.uv2 = np.concatenate(uv2) if uv2 else None
        self._drop_degenerate()
        self.has_uv = any("TEXCOORD_0" in p["attributes"] for p in doc["meshes"][0]["primitives"])
        skins = doc.get("skins", [])
        self.inverse_binds = None
        if skins:
            binds = accessor(doc, binc, skins[0]["inverseBindMatrices"])
            self.inverse_binds = _floats(binds, (len(binds), 16), "inverse bind matrices")

    def _skin_and_targets(self, doc, binc, at, prim, vid, verts):
        """Round 378: the joints and weights (four per mesh vertex) and each morph target's offsets per mesh vertex."""
        if ("JOINTS_0" in at) != ("WEIGHTS_0" in at):
            raise ValueError("incomplete skin vertex attributes")
        if "JOINTS_0" in at:
            if self.joints is None:
                self.joints, self.weights = np.zeros((verts, 4), np.int32), np.zeros((verts, 4), np.float32)
            joints = accessor(doc, binc, at["JOINTS_0"])
            if joints.dtype.kind != "u" or joints.shape != (len(vid), 4) or (
                    joints.size and joints.max() > np.iinfo(np.int32).max):
                raise ValueError("invalid skin joints")
            self.joints[vid] = joints
            weights = accessor(doc, binc, at["WEIGHTS_0"])
            self.weights[vid] = _floats(weights, (len(vid), 4), "skin weights")
        for t, target in enumerate(prim.get("targets", [])):
            while len(self.targets) <= t:
                self.targets.append(np.zeros((verts, 3), np.float32))
            delta = accessor(doc, binc, target["POSITION"])
            self.targets[t][vid] = _floats(delta, (len(vid), 3), "shape offsets")

    def _drop_degenerate(self):
        """Triangles with two corners on one mesh vertex (the binary can have them; Blender's mesh can't)."""
        t = self.loops.reshape(-1, 3)
        keep = (t[:, 0] != t[:, 1]) & (t[:, 1] != t[:, 2]) & (t[:, 0] != t[:, 2])
        if keep.all():
            return
        corners = np.repeat(keep, 3)
        self.loops, self.uv, self.normals = self.loops[corners], self.uv[corners], self.normals[corners]
        if self.uv2 is not None:
            self.uv2 = self.uv2[corners]
        self.slots = self.slots[keep]
