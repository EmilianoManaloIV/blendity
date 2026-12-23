# SPDX-License-Identifier: GPL-2.0-or-later
# AC2 snapshots arrive in Godot coordinates. Stage detached bodies before swapping.
extends RefCounted

const OFFER := {"versions":[2], "mode":"native",
	"features":["hull","trigger","material","filter","mixed"],
	"parts":65535, "vertices":64, "triangles":124}

var latest := {}
var needs_sync := false
var materials: Dictionary = ProjectSettings.get_setting("blendity/physics_materials", {})
var error := ""


static func integer(v, low: int, high: int) -> bool:
	return (v is int or v is float) and v >= low and v <= high and v == floorf(v)


static func decimal(v) -> bool:
	if not v is String or v.is_empty() or v.length() > 20:
		return false
	if v[0] == "0":
		return false
	return v.is_valid_int() and v[0] in "123456789" and (v.length() < 20 or v <= "18446744073709551615")


static func earlier(a: String, b: String) -> bool:
	return a.length() < b.length() or (a.length() == b.length() and a < b)


static func vector(v, count := 3) -> bool:
	if not v is Array or v.size() != count:
		return false
	for x in v:
		if not (x is float or x is int) or not absf(x) <= 1e6:
			return false
	return true


static func xyz(v: Array) -> Vector3:
	return Vector3(v[0], v[1], v[2])


static func hull(p: Dictionary) -> Shape3D:
	var vertices = p.get("vertices")
	var faces = p.get("triangles")
	if not vertices is Array or vertices.size() < 4 or vertices.size() > 64:
		return null
	if not faces is Array or faces.size() != 2 * vertices.size() - 4:
		return null
	var points := PackedVector3Array()
	for v in vertices:
		if not vector(v) or xyz(v) in points:
			return null
		points.append(xyz(v))
	var edges := {}
	var used := {}
	var volume := 0.0
	for f in faces:
		if not f is Array or f.size() != 3:
			return null
		for i in f:
			if not integer(i, 0, points.size() - 1):
				return null
			used[int(i)] = true
		for i in 3:
			var edge := Vector2i(f[i], f[(i+1)%3])
			if edges.has(edge):
				return null
			edges[edge] = true
		var a := points[int(f[0])]
		var normal := (points[int(f[1])] - a).cross(points[int(f[2])] - a)
		if normal.length_squared() == 0:
			return null
		volume += normal.dot(a - points[0])
		for point in points:
			if normal.normalized().dot(point - a) > 1e-6:
				return null
	for edge in edges:
		if not edges.has(Vector2i(edge.y, edge.x)):
			return null
	if used.size() != points.size() or volume <= 0:
		return null
	var shape := ConvexPolygonShape3D.new()
	shape.points = points
	return shape


static func valid_geometry(p: Dictionary) -> bool:
	match p.get("shape"):
		"box":
			if p.size() != 9 or not vector(p.get("size")):
				return false
			var size := xyz(p["size"])
			return size[size.min_axis_index()] >= 0.002
		"hull":
			return p.size() == 10
		"sphere", "capsule":
			var r = p.get("radius")
			if not vector([r], 1) or r < 0.001:
				return false
			if p.shape == "sphere":
				return p.size() == 9
			return p.size() == 10 and vector([p.get("height")], 1) and p.height > 2*r
	return false


func add_part(make_shape: Callable, p: Dictionary, groups: Dictionary) -> bool:
	error = "invalid part"
	if not vector(p.get("center")) or not vector(p.get("rotation"), 4):
		return false
	var r: Array = p.rotation
	var q := Quaternion(r[0], r[1], r[2], r[3])
	if absf(q.length_squared() - 1) >= 0.0001 or not valid_geometry(p):
		return false
	if not integer(p.get("layer"), 0, 31) or not integer(p.get("mask"), 0, 4294967295):
		return false
	if not p.get("trigger") is bool or not p.get("material") is String:
		return false
	var material: PhysicsMaterial
	if p.material != "":
		error = "unmapped or incompatible physics material"
		if p.trigger or not materials.get(p.material) is PhysicsMaterial:
			return false
		material = materials[p.material]
	error = "invalid geometry"
	var shape: Shape3D = hull(p) if p.shape == "hull" else make_shape.call(p)
	if shape == null:
		return false
	var key := [p.trigger, int(p.layer), int(p.mask), p.material]
	if not groups.has(key):
		var body: CollisionObject3D = Area3D.new() if p.trigger else StaticBody3D.new()
		body.name = "Blendity Collider"
		body.set_meta("blendity_part", "collider")
		body.set_meta("blendity_generated", true)
		body.set_meta("blendity_ac2", true)
		# A peer can scan our layer even if our own mask is empty.
		body.collision_layer = 0 if p.mask == 0 else 1 << int(p.layer)
		body.collision_mask = int(p.mask)
		if body is StaticBody3D:
			body.physics_material_override = material
		groups[key] = body
	var cs := CollisionShape3D.new()
	cs.name = "Part_" + p.part
	cs.set_meta("blendity_collider_id", p.part)
	cs.shape = shape
	cs.position = xyz(p.center)
	cs.quaternion = q.normalized()
	groups[key].add_child(cs)
	return true


static func supported(n: Node3D) -> bool:
	var world := n.global_transform if n.is_inside_tree() else n.transform
	return world.is_finite() and world.basis.is_conformal() and world.basis.determinant() > 0


func stage(n: Node3D, make_shape: Callable, j: Dictionary, groups: Dictionary) -> bool:
	error = "invalid static snapshot"
	if j.size() != 8 or not decimal(j.get("source")) or j.get("motion") != "static":
		return false
	if not j.get("parts") is Array or j.parts.is_empty():
		return false
	error = "unsupported scale or shear"
	if not supported(n):
		return false
	var previous := "0"
	for p in j.parts:
		error = "invalid part ID"
		if not p is Dictionary or not decimal(p.get("part")) or not earlier(previous, p.part):
			return false
		if not add_part(make_shape, p, groups):
			return false
		previous = p.part
	for body in groups.values():
		body.set_meta("blendity_ac2_source", j.source)
	return true
