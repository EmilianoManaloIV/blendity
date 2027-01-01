# SPDX-License-Identifier: GPL-2.0-or-later
# Paired static meshes. Keep scene references on nodes, never in the recovery catalog.
extends RefCounted

const Sync := preload("project_sync.gd")
const KEY := &"blendity_source127"
const MODE := &"blendity_instance127"
var pair := ""
var followers := {} # scoped source/level -> placement id -> MeshInstance3D


func key_for(j: Dictionary, level: int) -> String:
	var source = j.get("meshSource")
	if pair.is_empty() or not source is String or not source.begins_with("mesh_"):
		return ""
	if not Sync.decimal(source.substr(5)) or j.get("instanceMode", "follow") not in ["follow", "frozen", "unlinked"]:
		return ""
	if level < 0 or level >= 4 or j.get("level", 0) != level:
		return ""
	return "%s/%s/%d" % [pair, source, level]


static func _valid(n: MeshInstance3D, key: String) -> bool:
	if n == null or n.get_meta(KEY, "") != key or not n.mesh is ArrayMesh:
		return false
	if n.mesh.get_blend_shape_count() != 0 or n.mesh.get_surface_count() == 0:
		return false
	var path := n.mesh.resource_path
	return n.mesh.get_meta(KEY, "") == key and not n.mesh.resource_local_to_scene \
		and (path.is_empty() or "::" in path) and not n.get_meta("blendity_override", false)


func _members(a, key: String) -> Dictionary:
	var group: Dictionary = followers.get(key, {})
	for id in group.keys():
		var n = group[id]
		if not is_instance_valid(n) or not a.root.is_ancestor_of(n) or not _valid(n, key) \
				or n.get_meta(MODE, "") != "follow" or Sync.deleted(a, id):
			group.erase(id)
	followers[key] = group
	return group


# Build and validate every surface before clearing the resource. Temporarily
# detach followers so Godot cannot discard local overrides on a surface shrink.
static func _publish(a, group: Dictionary, active: ArrayMesh, fresh: ArrayMesh,
		mapping: PackedInt32Array, level: int) -> void:
	var choices := {}
	for id in group:
		var node: MeshInstance3D = group[id]
		choices[id] = a._local_choices(node)
		node.mesh = null
	if active != fresh:
		active.clear_surfaces()
		for index in fresh.get_surface_count():
			active.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, fresh.surface_get_arrays(index))
	for id in group:
		var node: MeshInstance3D = group[id]
		node.mesh = active
		node.set_meta(a.SURFACE_SLOTS, mapping)
		for index in node.get_surface_override_material_count():
			node.set_surface_override_material(index, null)
		a._restore_choices(node, choices[id])
		if level == 0:
			a.managed_meshes[id] = active
			a._assign_materials(id)
			if a.collider_msgs.has(id):
				a._on_collider(a.collider_msgs[id])
		else:
			a._lod_materials(id)
		a._lod_ranges(id)


# An owner and its followers have separate revision streams. A follower
# can bind the current source but never replace it, even on a newer stream.
static func canonical(j: Dictionary) -> bool:
	return j.get("meshSource") == "mesh_" + str(int(j.id))


# A preview cannot elect a new owner or resume a held placement.
func allows_preview(a, n: MeshInstance3D, j: Dictionary) -> bool:
	if not n.has_meta(KEY) and not j.has("meshSource") and not j.has("instanceMode"):
		return true
	var key := key_for(j, 0)
	if key.is_empty() or not canonical(j) or j.get("instanceMode", "follow") != "follow":
		return false
	if n.get_meta(MODE, "") != "follow" or not _valid(n, key):
		return false
	return followers.get(key, {}).get(int(j.id)) == n and writable(a, key)


func writable(a, key: String) -> bool:
	var group: Dictionary = followers.get(key, {})
	for id in group:
		var node = group[id]
		if not is_instance_valid(node) or not a.root.is_ancestor_of(node):
			continue
		if node.get_meta(KEY, "") == key and (not _valid(node, key) or Sync.deleted(a, id)):
			return false
	return true


func apply(a, n: MeshInstance3D, j: Dictionary, g, level := 0) -> bool:
	var key := key_for(j, level)
	var id := int(j.id)
	var previous: String = n.get_meta(KEY, key)
	if key.is_empty() or n.get_meta(MODE, "") == "unlinked":
		return false
	if n.get_meta("blendity_override", false) or (n.has_meta(KEY) and not _valid(n, previous)):
		return false
	if not n.has_meta(KEY) and n.mesh != null and (level != 0 or a.managed_meshes.get(id) != n.mesh):
		return false
	var mode: String = j.get("instanceMode", n.get_meta(MODE, "follow"))
	if mode == "follow" and not writable(a, key):
		return false
	var group := _members(a, key)
	if previous != key and not canonical(j) and not group.has(int(j.meshSource.substr(5))):
		return false
	if mode == "follow" and not canonical(j) and not group.is_empty():
		if group.has(id):
			return not j.has("revision126")
		followers.get(previous, {}).erase(id)
		var owner: int = group.keys()[0]
		var current: MeshInstance3D = group[owner]
		n.set_meta(KEY, key)
		n.set_meta(MODE, mode)
		group[id] = n
		_publish(a, {id:n}, current.mesh, current.mesh, current.get_meta(a.SURFACE_SLOTS), level)
		if level == 0 and a.meshes.has(owner):
			a.meshes[id] = a.meshes[owner]
			a.topology[id] = a.topology[owner]
		return true
	var fresh: ArrayMesh = g.build()
	g.pending_mesh = null # never offer this mutable resource to the legacy content cache
	if fresh == null or fresh.get_surface_count() != g.slots.size():
		return false
	if previous != key:
		followers.get(previous, {}).erase(id)
	if mode != "follow":
		group.erase(id)
		if n.mesh != null and n.has_meta(KEY):
			fresh = n.mesh.duplicate() as ArrayMesh
		else:
			n.set_meta(a.SURFACE_SLOTS, g.slots)
		fresh.set_meta(KEY, key)
		n.mesh = fresh
		n.set_meta(KEY, key)
		n.set_meta(MODE, mode)
		if level == 0:
			a.managed_meshes[id] = fresh
			a._assign_materials(id)
		return true
	var active: ArrayMesh = fresh if group.is_empty() else group.values()[0].mesh
	active.set_meta(KEY, key)
	n.set_meta(KEY, key)
	n.set_meta(MODE, mode)
	group[id] = n
	_publish(a, group, active, fresh, g.slots, level)
	if level == 0:
		for owner in group:
			a.meshes[owner] = g
			a.topology[owner] = "%s/%s" % [str(j.get("topology", 0)), str(j.get("verts", 0))]
	return true


# The snapshot has passed project.prepare. Only now may an incoming source
# change a saved resource. A late mesh worker leaves the previous mesh visible.
func reconnect(old, a) -> void:
	var saved := {}
	var staged := {}
	for id in old.objects:
		var prior = old.objects[id]
		var next = a.objects.get(id)
		if not prior is MeshInstance3D or not next is MeshInstance3D:
			continue
		for level in 4:
			var before: MeshInstance3D = prior if level == 0 else old._part(prior, "lod", level)
			var after: MeshInstance3D = next if level == 0 else a._part(next, "lod", level)
			if level > 0 and before != null and before.has_meta(KEY) and after == null:
				after = _delayed_level(a, id, next, before, level)
			_rebind(a, id, level, before, after, saved, staged)
	for key in saved:
		var group := _members(a, key)
		if group.is_empty():
			continue
		var source: MeshInstance3D = staged.get(key, saved[key])
		_publish(a, group, saved[key].mesh, source.mesh, source.get_meta(a.SURFACE_SLOTS), int(key.get_slice("/", 4)))


static func _delayed_level(a, id: int, parent: MeshInstance3D, before: MeshInstance3D, level: int) -> MeshInstance3D:
	if level >= a.lods.get(id, {}).get("screen", []).size() or not _valid(before, before.get_meta(KEY)):
		return null
	var child := MeshInstance3D.new()
	child.name = before.name
	child.set_meta(a.PART, "lod")
	child.set_meta("blendity_level", level)
	parent.add_child(child)
	return child


func _rebind(a, id: int, level: int, before: MeshInstance3D, after: MeshInstance3D,
		saved: Dictionary, staged: Dictionary) -> void:
	if before == null or after == null or not before.has_meta(KEY):
		return
	var key: String = before.get_meta(KEY)
	if not key.begins_with(pair + "/") or not _valid(before, key):
		return
	var previous: String = before.get_meta(MODE, "follow")
	var mode: String = after.get_meta(MODE, previous)
	if previous == "unlinked":
		mode = previous
	elif after.get_meta(KEY, key) != key:
		if mode != "frozen":
			return
		key = after.get_meta(KEY)
		after.mesh = before.mesh.duplicate()
		after.mesh.set_meta(KEY, key)
		after.set_meta(a.SURFACE_SLOTS, before.get_meta(a.SURFACE_SLOTS))
		if level == 0:
			a.managed_meshes[id] = after.mesh
			a._assign_materials(id)
		return
	if previous == "follow":
		saved[key] = before
	if mode == "follow" and after.has_meta(KEY):
		if str(id) == key.get_slice("/", 3).substr(5):
			staged[key] = after
		return
	if after.mesh != null and not after.has_meta(KEY):
		return
	after.mesh = before.mesh if mode == previous else before.mesh.duplicate()
	after.set_meta(KEY, key)
	after.set_meta(MODE, mode)
	after.set_meta(a.SURFACE_SLOTS, before.get_meta(a.SURFACE_SLOTS))
	var group: Dictionary = followers.get(key, {})
	followers[key] = group
	group.erase(id)
	if mode == "follow":
		group[id] = after
	if level == 0:
		a.managed_meshes[id] = after.mesh
		a._assign_materials(id)
