# SPDX-License-Identifier: GPL-2.0-or-later
# The glTF 2.0 binaries Live Link sends (docs/LIVELINK.md, "mesh"), read into Godot's layout: glTF's axes are Godot's
# own (right-handed, Y up, metres), so positions, normals and UVs come as they are; glTF's counter-clockwise front
# faces become Godot's clockwise ones. One surface per material slot, and for each vertex its mesh vertex (_VERT),
# which a "deform" message moves.
extends RefCounted

const COUNT := {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}

# What a mesh keeps for its deforms, surface by surface.
var positions: Array[PackedVector3Array] = []
var normals: Array[PackedVector3Array] = []
var uvs: Array[PackedVector2Array] = []
var uv2s: Array[PackedVector2Array] = []
var tangents: Array[PackedFloat32Array] = []
var _can_derive_frame: Array[bool] = []
var static_key := ""
var pending_mesh: WeakRef
var has_joints := false
var indices: Array[PackedInt32Array] = []     # Godot's clockwise order
var gltf_tris: Array[PackedInt32Array] = []   # glTF's order (the face normals' sign)
var vertex_of: Array[PackedInt32Array] = []
var normal_group: Array[PackedInt32Array] = []
var slots: PackedInt32Array = PackedInt32Array()
var joints: Array[PackedInt32Array] = []       # (round 378) four per vertex, when the mesh is skinned
var weights: Array[PackedFloat32Array] = []
var targets: Array = []                        # (round 378) [target][surface] -> PackedVector3Array of offsets
var inverse_binds: Array[Transform3D] = []     # (round 378) one per joint (glTF's axes are Godot's)


static func _parse(glb: PackedByteArray) -> Array:
	if glb.size() < 20 or glb.decode_u32(0) != 0x46546C67 or glb.decode_u32(4) != 2:
		return []
	var doc = null
	var bin := PackedByteArray()
	var off := 12
	var length := glb.decode_u32(8)
	if length != glb.size():
		return []
	while off + 8 <= length:
		var size := glb.decode_u32(off)
		var kind := glb.decode_u32(off + 4)
		off += 8
		if size > length - off:
			return []
		if kind == 0x4E4F534A:
			doc = JSON.parse_string(glb.slice(off, off + size).get_string_from_utf8())
		elif kind == 0x004E4942:
			bin = glb.slice(off, off + size)
		off += size
	if typeof(doc) != TYPE_DICTIONARY:
		return []
	return [doc, bin]


static func _uint(value: Variant) -> int:
	if typeof(value) in [TYPE_INT, TYPE_FLOAT] and value >= 0 and value <= 4294967295 and int(value) == value:
		return int(value)
	return -1


static func _entry(items: Variant, key: Variant) -> Dictionary:
	var i := _uint(key)
	if items is Array and i >= 0 and i < items.size() and items[i] is Dictionary:
		return items[i]
	return {}


# Check the entire dense accessor against its own view before allocating.
static func _floats(doc: Dictionary, bin: PackedByteArray, index: Variant, kind: String,
		types: Array = [5126], expected := -1) -> PackedFloat32Array:
	var r := PackedFloat32Array()
	var a := _entry(doc.get("accessors"), index)
	if a.get("type") != kind or a.has("sparse"):
		return r
	var view := _entry(doc.get("bufferViews"), a.get("bufferView"))
	var count := _uint(a.get("count"))
	var component := _uint(a.get("componentType"))
	if not types.has(component) or count <= 0 or (expected >= 0 and count != expected):
		return r
	var normalized: bool = a.get("normalized", false) == true
	if normalized != (kind == "VEC2" and component != 5126):
		return r
	var n: int = COUNT[kind]
	var width: int = {5121: 1, 5123: 2, 5125: 4, 5126: 4}[component]
	var base := _uint(view.get("byteOffset", 0))
	var offset := _uint(a.get("byteOffset", 0))
	var length := _uint(view.get("byteLength"))
	var stride := _uint(view.get("byteStride", n * width))
	if view.get("buffer", 0) != 0 or base < 0 or offset < 0 or base + length > bin.size():
		return r
	if stride < n * width or stride > 252 or offset + (count - 1) * stride + n * width > length:
		return r
	if r.resize(count * n) != OK:
		return PackedFloat32Array()
	for i in count:
		var start := base + i * stride + offset
		for c in n:
			var pos := start + c * width
			var value := 0.0
			match component:
				5126: value = bin.decode_float(pos)
				5125: value = bin.decode_u32(pos)
				5123: value = bin.decode_u16(pos)
				5121: value = bin.decode_u8(pos)
			if not is_finite(value):
				return PackedFloat32Array()
			if normalized:
				value /= 255.0 if width == 1 else 65535.0
			r[i * n + c] = value
	return r


## The mesh read, or false when the binary isn't one.
func read(glb: PackedByteArray) -> bool:
	var parsed := _parse(glb)
	if parsed.is_empty():
		return false
	var doc: Dictionary = parsed[0]
	var bin: PackedByteArray = parsed[1]
	var prims: Variant = _entry(doc.get("meshes"), 0).get("primitives")
	if not positions.is_empty() or not prims is Array or prims.is_empty() or prims.size() > 256:
		return false
	for prim in prims:
		if not prim is Dictionary or not _read_primitive(doc, bin, prim):
			return false
	var skins: Variant = doc.get("skins", [])
	if not skins is Array:
		return false
	if skins.is_empty() and targets.is_empty() and not has_joints:
		var digest := HashingContext.new()
		digest.start(HashingContext.HASH_SHA256)
		digest.update(glb)
		static_key = digest.finish().hex_encode()
	if not skins.is_empty():
		var m := _floats(doc, bin, _entry(skins, 0).get("inverseBindMatrices"), "MAT4")
		if m.is_empty():
			return false
		for b in m.size() / 16:
			var o := b * 16  # (column-major: each column the basis's x, y, z, then the origin)
			inverse_binds.append(Transform3D(Basis(Vector3(m[o], m[o + 1], m[o + 2]), Vector3(m[o + 4], m[o + 5], m[o + 6]), Vector3(m[o + 8], m[o + 9], m[o + 10])),
				Vector3(m[o + 12], m[o + 13], m[o + 14])))
	return true


func _read_primitive(doc: Dictionary, bin: PackedByteArray, prim: Dictionary) -> bool:
	if prim.get("mode", 4) != 4 or not prim.get("attributes") is Dictionary:
		return false
	var at: Dictionary = prim["attributes"]
	var p := _floats(doc, bin, at.get("POSITION"), "VEC3")
	var verts := p.size() / 3
	if verts == 0:
		return false
	var nm := _floats(doc, bin, at.get("NORMAL"), "VEC3", [5126], verts)
	var t := _floats(doc, bin, at.get("TEXCOORD_0"), "VEC2", [5126, 5121, 5123], verts)
	var chart := _floats(doc, bin, at.get("TEXCOORD_1"), "VEC2", [5126, 5121, 5123], verts)
	var tangent := _floats(doc, bin, at.get("TANGENT"), "VEC4", [5126], verts)
	var v := _floats(doc, bin, at.get("_VERT"), "SCALAR", [5126, 5125], verts)
	if (at.has("NORMAL") and nm.is_empty()) or (at.has("TEXCOORD_0") and t.is_empty()):
		return false
	if (at.has("TEXCOORD_1") and chart.is_empty()) or (at.has("TANGENT") and tangent.is_empty()):
		return false
	if at.has("_VERT") and v.is_empty():
		return false
	var uv2 := PackedVector2Array()
	if not chart.is_empty():
		uv2.resize(verts)
	var pos := PackedVector3Array()
	var nrm := PackedVector3Array()
	var uv := PackedVector2Array()
	var vof := PackedInt32Array()
	pos.resize(verts)
	nrm.resize(verts)
	uv.resize(verts)
	vof.resize(verts)
	for i in verts:
		if not chart.is_empty():
			uv2[i] = Vector2(chart[i * 2], chart[i * 2 + 1])
		if not tangent.is_empty() and absf(tangent[i * 4 + 3]) != 1.0:
			return false
		pos[i] = Vector3(p[i * 3], p[i * 3 + 1], p[i * 3 + 2])
		nrm[i] = Vector3(nm[i * 3], nm[i * 3 + 1], nm[i * 3 + 2]) if nm.size() >= verts * 3 else Vector3.UP
		uv[i] = Vector2(t[i * 2], t[i * 2 + 1]) if t.size() >= verts * 2 else Vector2.ZERO
		if not v.is_empty() and (v[i] < 0 or v[i] > 2147483647 or floorf(v[i]) != v[i]):
			return false
		vof[i] = int(v[i]) if not v.is_empty() else i
	var idx: PackedFloat32Array = _floats(doc, bin, prim.get("indices"), "SCALAR", [5121, 5123, 5125])
	if idx.is_empty() or idx.size() % 3 != 0:
		return false
	for index in idx:
		if index >= verts:
			return false
	var cw := PackedInt32Array()
	var ccw := PackedInt32Array()
	cw.resize(idx.size())
	ccw.resize(idx.size())
	for i in range(0, idx.size() - 2, 3):
		ccw[i] = int(idx[i])
		ccw[i + 1] = int(idx[i + 1])
		ccw[i + 2] = int(idx[i + 2])
		cw[i] = int(idx[i])
		cw[i + 1] = int(idx[i + 2])
		cw[i + 2] = int(idx[i + 1])
	positions.append(pos)
	normals.append(nrm)
	uvs.append(uv)
	uv2s.append(uv2)
	tangents.append(tangent)
	_can_derive_frame.append(not nm.is_empty() and not t.is_empty())
	if not prim.get("extras", {}) is Dictionary:
		return false
	indices.append(cw)
	gltf_tris.append(ccw)
	vertex_of.append(vof)
	normal_group.append(_normal_groups(vof, nrm))
	var extras: Dictionary = prim.get("extras", {})
	var slot := _uint(extras.get("slot", slots.size()))
	if slot < 0 or slot > 2147483647:
		return false
	slots.append(slot)
	return _read_skin_and_targets(doc, bin, prim, at, verts)


## Round 378: a primitive's joints and weights, and its morph targets' offsets.
func _read_skin_and_targets(doc: Dictionary, bin: PackedByteArray, prim: Dictionary, at: Dictionary, verts: int) -> bool:
	var jt := PackedInt32Array()
	var wt := PackedFloat32Array()
	if at.has("JOINTS_0") or at.has("WEIGHTS_0"):
		var jf: PackedFloat32Array = _floats(doc, bin, at.get("JOINTS_0"), "VEC4", [5121, 5123], verts)
		wt = _floats(doc, bin, at.get("WEIGHTS_0"), "VEC4", [5126], verts)
		if jf.is_empty() or wt.is_empty():
			return false
		has_joints = true
		jt.resize(jf.size())
		for i in jf.size():
			jt[i] = int(jf[i])
	joints.append(jt)
	weights.append(wt)
	var list: Variant = prim.get("targets", [])
	if not list is Array or (positions.size() > 1 and targets.size() != list.size()):
		return false
	for t in list.size():
		var d: PackedFloat32Array = _floats(doc, bin, _entry(list, t).get("POSITION"), "VEC3", [5126], verts)
		if d.is_empty():
			return false
		var offs := PackedVector3Array()
		offs.resize(verts)
		for i in verts:
			offs[i] = Vector3(d[i * 3], d[i * 3 + 1], d[i * 3 + 2])
		if targets.size() <= t:
			targets.append([])
		targets[t].append(offs)
	return true


## Each vertex's group: the first vertex with its mesh vertex and its normal (a split by UV alone stays smooth across;
## a split by normal, a hard edge, stays hard).
static func _normal_groups(vof: PackedInt32Array, nrm: PackedVector3Array) -> PackedInt32Array:
	var groups := PackedInt32Array()
	groups.resize(vof.size())
	var first := {}
	for i in vof.size():
		var key := "%d:%s" % [vof[i], str(nrm[i])]
		if not first.has(key):
			first[key] = i
		groups[i] = first[key]
	return groups


func vertex_count() -> int:
	var n := 0
	for p in positions:
		n += p.size()
	return n


## The surfaces as an ArrayMesh.
func build(shape_names: Array = []) -> ArrayMesh:
	var mesh := ArrayMesh.new()
	var keyed := not targets.is_empty() and shape_names.size() == targets.size()
	if keyed:  # (round 378: blend shapes as whole positions - normalized - so no mode's offsets are guessed)
		mesh.blend_shape_mode = Mesh.BLEND_SHAPE_MODE_NORMALIZED
		for name in shape_names:
			mesh.add_blend_shape(StringName(str(name)))
	for s in positions.size():
		var arrays := []
		arrays.resize(Mesh.ARRAY_MAX)
		arrays[Mesh.ARRAY_VERTEX] = positions[s]
		arrays[Mesh.ARRAY_NORMAL] = normals[s]
		arrays[Mesh.ARRAY_TEX_UV] = uvs[s]
		if not uv2s[s].is_empty():
			arrays[Mesh.ARRAY_TEX_UV2] = uv2s[s]
		# Godot otherwise packs an arbitrary normal-derived tangent. Keep
		# this render fallback separate from the transmitted channels.
		var frame := tangents[s]
		if frame.is_empty() and _can_derive_frame[s]:
			frame = _surface_frame(s)
		if not frame.is_empty():
			arrays[Mesh.ARRAY_TANGENT] = frame
		arrays[Mesh.ARRAY_INDEX] = indices[s]
		if s < joints.size() and joints[s].size() == positions[s].size() * 4:  # (round 378: the skin's four joints and weights)
			arrays[Mesh.ARRAY_BONES] = joints[s]
			arrays[Mesh.ARRAY_WEIGHTS] = weights[s]
		var shapes := []
		for t in targets.size() if keyed else 0:
			var shape := []
			shape.resize(Mesh.ARRAY_MAX)
			var p := PackedVector3Array(positions[s])
			var offs: PackedVector3Array = targets[t][s]
			for i in p.size():
				p[i] += offs[i]
			shape[Mesh.ARRAY_VERTEX] = p
			shape[Mesh.ARRAY_NORMAL] = normals[s]
			if not frame.is_empty():
				shape[Mesh.ARRAY_TANGENT] = frame
			shapes.append(shape)
		mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays, shapes)
	pending_mesh = weakref(mesh) if not static_key.is_empty() else null
	return mesh


## A deform's positions (float32 x, y, z per mesh vertex, glTF's axes) onto every surface's vertices, normals worked
## out again: false when a vertex names a mesh vertex the deform doesn't have.
func deform(data: PackedByteArray) -> bool:
	var count := data.size() / 12
	if data.size() % 12 != 0:
		return false
	for offset in range(0, data.size(), 4):
		if not is_finite(data.decode_float(offset)):
			return false
	for surface in vertex_of:
		for vertex in surface:
			if vertex < 0 or vertex >= count:
				return false
	static_key = ""
	pending_mesh = null
	for s in positions.size():
		var pos: PackedVector3Array = positions[s]
		var vof: PackedInt32Array = vertex_of[s]
		for i in vof.size():
			var v := vof[i]
			pos[i] = Vector3(data.decode_float(v * 12), data.decode_float(v * 12 + 4), data.decode_float(v * 12 + 8))
		positions[s] = pos
		normals[s] = _smooth_normals(s)
		if not tangents[s].is_empty():
			tangents[s] = _surface_frame(s)
	return true


## Area-weighted face normals summed over each normal group (glTF's order: (b - a) x (c - a) faces out).
func _smooth_normals(s: int) -> PackedVector3Array:
	var pos: PackedVector3Array = positions[s]
	var groups: PackedInt32Array = normal_group[s]
	var tris: PackedInt32Array = gltf_tris[s]
	var sum := PackedVector3Array()
	sum.resize(pos.size())
	for t in range(0, tris.size() - 2, 3):
		var a := tris[t]
		var b := tris[t + 1]
		var c := tris[t + 2]
		var n := (pos[b] - pos[a]).cross(pos[c] - pos[a])
		for v in [a, b, c]:
			sum[groups[v]] += n
	var out := PackedVector3Array()
	out.resize(pos.size())
	for i in pos.size():
		var g := sum[groups[i]]
		out[i] = g.normalized() if g.length_squared() > 1e-20 else normals[s][i]
	return out


# Split UV islands have separate indices even when _VERT is shared. For
# authored frames on deform keep W. Otherwise derive W from the V derivative
# in the received UV convention, before Godot's triangle order reversal.
func _surface_frame(s: int) -> PackedFloat32Array:
	var pos := positions[s]
	var uv := uvs[s]
	var tris := gltf_tris[s]
	var derive := tangents[s].is_empty()
	var values := PackedFloat32Array() if derive else tangents[s]
	var directions := PackedVector3Array()
	var bitangents := PackedVector3Array()
	directions.resize(pos.size())
	if derive:
		bitangents.resize(pos.size())
		values.resize(4 * pos.size())
	for t in range(0, tris.size(), 3):
		var a := tris[t]
		var b := tris[t + 1]
		var c := tris[t + 2]
		var u := uv[b] - uv[a]
		var v := uv[c] - uv[a]
		var determinant := u.cross(v)
		if not is_finite(determinant) or absf(determinant) <= 1e-12:
			continue
		var ab := pos[b] - pos[a]
		var ac := pos[c] - pos[a]
		var direction := (ab * v.y - ac * u.y) / determinant
		var across := (ac * u.x - ab * v.x) / determinant if derive else Vector3.ZERO
		if not direction.is_finite() or not across.is_finite():
			continue
		for corner in [a, b, c]:
			directions[corner] += direction
			if derive:
				bitangents[corner] += across
	for i in pos.size():
		var normal := normals[s][i].normalized()
		if not normal.is_finite() or normal.is_zero_approx():
			if derive:
				return PackedFloat32Array()
			continue
		var axis := directions[i].slide(normal)
		var k := i * 4
		if derive:
			var orientation := normal.cross(axis).dot(bitangents[i])
			if not is_finite(orientation) or orientation == 0 or not is_finite(axis.length_squared()) or axis.length_squared() <= 1e-20:
				return PackedFloat32Array()
			values[k + 3] = -1.0 if orientation < 0 else 1.0
		if axis.length_squared() <= 1e-20:
			axis = Vector3(values[k], values[k + 1], values[k + 2]).slide(normal)
		if axis.length_squared() <= 1e-20:
			axis = Vector3.RIGHT.slide(normal) if absf(normal.x) < 0.9 else Vector3.UP.slide(normal)
		axis = axis.normalized()
		values[k] = axis.x
		values[k + 1] = axis.y
		values[k + 2] = axis.z
	return values
