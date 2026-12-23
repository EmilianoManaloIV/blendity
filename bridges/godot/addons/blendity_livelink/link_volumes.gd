# SPDX-License-Identifier: GPL-2.0-or-later
# Only committed sets and shape memberships belong in the saved scene.
extends RefCounted

const AC := preload("link_colliders.gd")
const Runtime := preload("volumes/runtime.gd")
const GROUPS := &"blendity_volume_groups"
const MEMBERS := &"blendity_volume_members"
const ANALYTIC := &"blendity_analytic"

var latest := {}
var pending := {}
var attached := {}
var groups := {}
var root: Node3D


func adopt(link: Node3D, objects: Dictionary) -> void:
	root = link
	groups = root.get_meta(GROUPS, {})
	for obj in objects.values():
		for area in obj.get_children():
			if area is Area3D and (area.has_meta(ANALYTIC) or area.has_meta("blendity_ac2")):
				for cs in area.get_children():
					if cs is CollisionShape3D:
						for key in cs.get_meta(MEMBERS, {}):
							_track(key, cs)


func _track(key: String, cs: CollisionShape3D) -> void:
	if not attached.has(key):
		attached[key] = []
	attached[key].append(cs)


func _retire(key: String) -> void:
	pending.erase(key)
	groups.erase(key)
	if groups.is_empty():
		root.remove_meta(GROUPS)
	for cs in attached.get(key, []):
		if not is_instance_valid(cs):
			continue
		var links: Dictionary = cs.get_meta(MEMBERS, {})
		links.erase(key)
		if not links.is_empty():
			continue
		cs.remove_meta(MEMBERS)
		var area: Node = cs.get_parent()
		if area != null and area.get_meta(ANALYTIC, "") == key:
			area.remove_meta(ANALYTIC)
			if cs.get_child_count() or cs.get_script() != null:
				cs.shape = null
			else:
				cs.free()
			if not area.get_child_count() and area.get_script() == null:
				area.free()
	attached.erase(key)


func reset() -> void:
	latest.clear()
	pending.clear()
	for key in attached.keys() + groups.keys():
		_retire(key)


func invalidate(id: int, triggers_only := false) -> void:
	for key in pending.keys():
		for m in pending[key].members:
			if m is Dictionary and m.get("owner") == str(id) and (not triggers_only or m.get("shape") in ["part", "all"]):
				pending.erase(key)
				break
	for key in groups.keys():
		for m in groups[key].members:
			if m.owner == str(id) and (not triggers_only or m.shape in ["part", "all"]):
				_retire(key)
				break


static func _valid_effect(p, profiles: Array) -> bool:
	if not p is Dictionary or p.size() != 6 or not AC.decimal(p.get("id")) or p.id not in profiles:
		return false
	if not AC.integer(p.get("version"), 1, 4294967295) or not p.get("fields") is Dictionary:
		return false
	if not p.get("purpose") is String or not p.get("key") is String or not p.get("label") is String:
		return false
	if not p.purpose.is_valid_ascii_identifier() or p.purpose.length() > 64:
		return false
	for c in p.key:
		if c not in "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.:-":
			return false
	if p.fields.size() > 64 or p.key.length() > 128 or p.label.to_utf8_buffer().size() > 256:
		return false
	for k in p.fields:
		var f = p.fields[k]
		if not k.is_valid_ascii_identifier() or k.length() > 64 or not f is Dictionary or f.size() != 2:
			return false
		var v = f.get("value")
		match f.get("type"):
			"bool":
				if not v is bool:
					return false
			"int":
				if not AC.integer(v, -2147483648, 2147483647):
					return false
			"number":
				if not (v is float or v is int) or not is_finite(v):
					return false
			"string":
				if not v is String or v.to_utf8_buffer().size() > 1024:
					return false
			_:
				return false
	return true


static func _settings(j: Dictionary) -> bool:
	if j.size() != 20 or not j.get("name") is String or not j.get("members") is Array:
		return false
	if not AC.integer(j.get("count"), 1, 256) or not AC.integer(j.get("index"), 0, j.count - 1):
		return false
	if j.count > 1 and j.members.is_empty():
		return false
	for k in ["enabled", "actors", "cameras", "listeners"]:
		if not j.get(k) is bool:
			return false
	if not AC.integer(j.get("mask"), 0, 4294967295) or not AC.integer(j.get("priority"), -2147483648, 2147483647):
		return false
	if not AC.vector(j.get("color"), 4) or not AC.vector([j.get("distance"), j.get("transition"), j.get("weight")]):
		return false
	for value in j.color + [j.weight]:
		if value < 0 or value > 1:
			return false
	if j.distance < 0 or j.transition < 0 or not j.get("profiles") is Array or not j.get("effects") is Array:
		return false
	var ids := {}
	for profile in j.profiles:
		if not profile is String or profile.is_empty() or ids.has(profile):
			return false
		ids[profile] = false
	for p in j.effects:
		if not _valid_effect(p, j.profiles) or ids[p.id]:
			return false
		ids[p.id] = true
	return true


func receive(j: Dictionary, objects: Dictionary) -> void:
	if not AC.decimal(j.get("group")) or not AC.decimal(j.get("seq")):
		pending.clear()
		return
	var key: String = j.group
	var prev: String = latest.get(key, "0")
	if AC.earlier(j.seq, prev):
		return
	if j.seq != prev:
		_retire(key)
		latest[key] = j.seq
	elif not pending.has(key):
		return
	var state: Dictionary = pending.get(key, {})
	pending.erase(key)
	var size: int = j.get(0, 0)
	j.erase(0)
	if j.get("op") != "set" or not _settings(j):
		return
	var header := j.duplicate()
	header.erase("index")
	header.erase("members")
	if state.is_empty():
		state = {"header": header, "next": 0, "members": [], "bytes": 0}
	if j.index != state.next or header != state.header:
		return
	if size == 0:
		size = JSON.stringify(j).to_utf8_buffer().size()
	state.bytes += size
	if size > 1048576 or state.bytes > 16777216 or state.members.size() + j.members.size() > 65535:
		return
	state.members.append_array(j.members)
	state.next += 1
	if state.next < j.count:
		pending[key] = state
		return
	header.members = state.members
	header.index = 0
	header.count = 1
	if not _publish(header, objects):
		push_warning("Blendity volume group %s has invalid or unresolved sensors" % key)


# Bake the full affine transform into the convex points. Godot physics does
# not support arbitrary shear or nonuniform scale on CollisionShape3D.
static func _geometry(m: Dictionary) -> Shape3D:
	if m.size() != 8 or m.part != "0" or not AC.vector(m.get("local"), 16):
		return null
	var a: Array = m.local
	if a[3] != 0 or a[7] != 0 or a[11] != 0 or a[15] != 1:
		return null
	var b := Basis(AC.xyz(a), AC.xyz(a.slice(4)), AC.xyz(a.slice(8)))
	var origin := AC.xyz(a.slice(12))
	var points := PackedVector3Array()
	if m.shape == "box":
		if not AC.vector(m.get("half")):
			return null
		var h := AC.xyz(m.half)
		if h[h.min_axis_index()] <= 0:
			return null
		for i in 8:
			points.append(Vector3(h.x if i & 1 else -h.x, h.y if i & 2 else -h.y, h.z if i & 4 else -h.z))
	elif m.shape == "convex" and m.get("vertices") is Array:
		if m.vertices.size() > 65535:
			return null
		for v in m.vertices:
			if not AC.vector(v):
				return null
			points.append(AC.xyz(v))
	if points.size() < 4:
		return null
	var axis := Vector3.ZERO
	var normal := Vector3.ZERO
	var solid := false
	for i in points.size():
		points[i] = (b * points[i] + origin) * Vector3(-1, 1, 1)
		var delta := points[i] - points[0]
		if axis == Vector3.ZERO:
			axis = delta
		elif normal == Vector3.ZERO:
			normal = axis.cross(delta)
		elif normal.dot(delta) != 0:
			solid = true
	if not solid:
		return null
	var shape := ConvexPolygonShape3D.new()
	shape.points = points
	return shape


static func _parts(obj: Node3D, source: String) -> Dictionary:
	var parts := {}
	for area in obj.get_children():
		if not area is Area3D or not area.has_meta("blendity_ac2") or area.get_meta("blendity_ac2_source", "") != source:
			continue
		for cs in area.get_children():
			if cs is CollisionShape3D and cs.has_meta("blendity_collider_id") and cs.shape != null:
				var part = cs.get_meta("blendity_collider_id")
				if parts.has(part):
					return {}
				parts[part] = cs
	return parts


func _publish(j: Dictionary, objects: Dictionary) -> bool:
	var seen := {}
	var cache := {}
	var links := {}
	var sensors := []
	var references := 0
	for m in j.members:
		if not m is Dictionary or not AC.decimal(m.get("id")) or seen.has(m.id):
			return false
		seen[m.id] = true
		if not AC.decimal(m.get("owner")) or not m.get("enabled") is bool or not m.has_all(["part", "source", "shape"]):
			return false
		var obj: Node3D = objects.get(int(m.owner))
		if not is_instance_valid(obj) or str(int(m.owner)) != m.owner or not AC.supported(obj):
			return false
		if m.shape in ["part", "all"]:
			if m.size() != 6 or not AC.decimal(m.source) or (m.shape == "all" and m.part != "0"):
				return false
			var pair := [m.owner, m.source]
			if not cache.has(pair):
				cache[pair] = _parts(obj, m.source)
			var parts: Dictionary = cache[pair]
			if parts.is_empty() or (m.shape == "part" and not parts.has(m.part)):
				return false
			if j.enabled and m.enabled:
				references += parts.size() if m.shape == "all" else 1
				if references > 1048576:
					return false
				for cs in parts.values() if m.shape == "all" else [parts[m.part]]:
					if not links.has(cs):
						links[cs] = []
					links[cs].append(m.id)
		else:
			if m.source != "0" and not AC.decimal(m.source):
				return false
			var shape := _geometry(m)
			if shape == null:
				return false
			if j.enabled and m.enabled:
				sensors.append([obj, shape, m.id])

	for entry in sensors:
		var area := Area3D.new()
		area.name = "Blendity Sensor"
		area.set_meta(ANALYTIC, j.group)
		area.collision_layer = 0
		area.collision_mask = int(j.mask)
		var cs := CollisionShape3D.new()
		cs.shape = entry[1]
		area.add_child(cs)
		entry[0].add_child(area, true)
		area.owner = root.owner
		cs.owner = root.owner
		links[cs] = [entry[2]]
	for cs in links:
		var memberships: Dictionary = cs.get_meta(MEMBERS, {})
		memberships[j.group] = links[cs]
		cs.set_meta(MEMBERS, memberships)
		_track(j.group, cs)
	groups[j.group] = j
	root.set_meta(GROUPS, groups)
	for child in root.get_children():
		if child.get_script() == Runtime:
			return true
	var runtime := Runtime.new()
	runtime.name = "BlendityVolumes"
	root.add_child(runtime, true)
	runtime.owner = root.owner
	return true
