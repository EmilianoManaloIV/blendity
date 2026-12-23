# SPDX-License-Identifier: GPL-2.0-or-later
# One cache per applier. Binding identities, overrides, skeletons, LOD children
# and physics stay on their original nodes. Deforms always build a new mesh.
@tool
extends RefCounted

const MAX_ENTRIES := 4096
var _resources := {}


func clear() -> void:
	_resources.clear()


func _forget(key: String, entry: WeakRef) -> void:
	if _resources.get(key) == entry:
		_resources.erase(key)


func ll125_reset() -> void:
	clear()


## The staged receiver may already have built the mesh. Consume this reference
## once, so a rejected packet cannot replace an existing local assignment.
func ll125_applied(applier, j: Dictionary) -> void:
	if j.get("t") != "mesh":
		return
	var id := int(j.get("id", 0))
	var source = applier.meshes.get(id)
	if source == null or source.pending_mesh == null:
		return
	var fresh: ArrayMesh = source.pending_mesh.get_ref()
	source.pending_mesh = null
	var node = applier.objects.get(id)
	if fresh == null or not is_instance_valid(node) or not node is MeshInstance3D or node.mesh != fresh:
		return
	if node.skin == null and not applier.skins.has(id):
		node.mesh = _resolve(source, [], fresh)


## Direct integration before building. The key belongs to the validated source.
func acquire(source, _payload: PackedByteArray, shapes: Array = []) -> ArrayMesh:
	var mesh := _resolve(source, shapes, null)
	source.pending_mesh = null
	return mesh


func _resolve(source, shapes: Array, fresh: ArrayMesh) -> ArrayMesh:
	var key: String = source.static_key
	if key.is_empty():
		return source.build(shapes) if fresh == null else fresh
	var existing: WeakRef = _resources.get(key)
	if existing != null:
		var shared: ArrayMesh = existing.get_ref()
		if shared != null and shared.resource_path.is_empty() and not shared.resource_local_to_scene:
			return shared
	if fresh == null:
		fresh = source.build(shapes)
	if _resources.size() >= MAX_ENTRIES:
		_resources.erase(_resources.keys()[0])
	var entry: WeakRef = weakref(fresh)
	_resources[key] = entry
	fresh.changed.connect(_forget.bind(key, entry), CONNECT_ONE_SHOT)
	return fresh
