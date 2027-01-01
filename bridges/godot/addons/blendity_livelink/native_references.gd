# SPDX-License-Identifier: GPL-2.0-or-later
# Read a just-saved scene on scene_saved. The caller supplies the matching
# paired session. Missing rows are never evidence of deletion.
extends RefCounted

const Sync := preload("project_sync.gd")
const LIMIT := 8388608
const CHUNK := 2048
const GRANT := 16
var offered := false
var native_path := ""
var request := ""
var offset := 0
var payload := PackedByteArray()
var bindings := {}
var indexed := false
var observed := {}
var deleted := {}
var source_scene: WeakRef
var save_mode := false
var include_autosaves := false
var epoch := ""
var scope := ""
var frozen := {}
var in_flight := {}
var acknowledged := {}
var acknowledged_epoch := ""
var last_request := ""
var paired_scene: WeakRef

const Applier := preload("link_applier.gd")
const MAX_VERTICES := 262144
const MAX_INDICES := 1572864


static func _native(node: Node, scene: Node) -> bool:
	var cursor := node
	while cursor != null:
		if cursor == scene.get_node_or_null(Applier.ROOT_NAME):
			return false
		for marker in ["blendity_link", "blendity_id", "blendity_source127", "blendity_pair126", "blendity_lighting", "blendity_analytic"]:
			if cursor.has_meta(marker):
				return false
		if cursor == scene:
			return true
		cursor = cursor.get_parent()
	return false


static func _surface(mesh: Mesh, surface: int, xyz: Array, indices: Array) -> bool:
	if mesh is ArrayMesh:
		if mesh.surface_get_primitive_type(surface) != Mesh.PRIMITIVE_TRIANGLES:
			return false
	elif not mesh is PrimitiveMesh or mesh is PointMesh:
		return false
	var arrays := mesh.surface_get_arrays(surface)
	if arrays.size() != Mesh.ARRAY_MAX or not arrays[Mesh.ARRAY_VERTEX] is PackedVector3Array:
		return false
	var vertices: PackedVector3Array = arrays[Mesh.ARRAY_VERTEX]
	var base := floori(xyz.size() / 3.0)
	if vertices.is_empty() or base + vertices.size() > MAX_VERTICES:
		return false
	for point in vertices:
		if not point.is_finite():
			return false
		xyz.append_array([-point.x, point.y, point.z])
	var raw = arrays[Mesh.ARRAY_INDEX]
	var indexed: bool = raw != null and not raw.is_empty()
	var count: int = raw.size() if indexed else vertices.size()
	if count % 3 or indices.size() + count > MAX_INDICES:
		return false
	# Godot's clockwise winding and the X reflection cancel.
	for i in count:
		var index: int = raw[i] if indexed else i
		if index < 0 or index >= vertices.size():
			return false
		if i % 3 != 0 and indices[-1] == base + index:
			return false
		if i % 3 == 2 and indices[-2] == base + index:
			return false
		indices.append(base + index)
	return true


static func placement(node: MeshInstance3D, scene: Node, object: String, asset: String) -> Dictionary:
	var mesh := node.mesh
	if mesh == null or not node.is_inside_tree() or not _native(node, scene):
		return {}
	if node.skin != null or node.get_blend_shape_count() or mesh.has_meta("blendity_source127"):
		return {}
	var xyz := []
	var indices := []
	for surface in mesh.get_surface_count():
		if not _surface(mesh, surface, xyz, indices):
			return {}
	var t := node.global_transform
	if indices.is_empty() or not t.is_finite():
		return {}
	var x := t.basis.x
	var y := t.basis.y
	var z := t.basis.z
	var p := t.origin
	var layers := []
	for layer in range(1, 21):
		if node.get_layer_mask_value(layer):
			layers.append(str(layer))
	var groups := []
	for group in node.get_groups():
		if not String(group).begins_with("_"):
			groups.append(String(group))
	groups.sort()
	var cursor: Node = node
	while cursor != scene and cursor.scene_file_path.is_empty():
		cursor = cursor.get_parent()
	return {"object":object, "component":"mesh", "asset":asset, "name":String(node.name),
		"world":[x.x,-x.y,-x.z,0, -y.x,y.y,y.z,0, -z.x,z.y,z.z,0, -p.x,p.y,p.z,1],
		"positions":xyz, "triangles":indices, "layers":layers, "collections":groups,
		"prefab":cursor.scene_file_path if cursor != scene else "", "visible":node.is_visible_in_tree()}


static func _asset(mesh: Mesh) -> String:
	var path := mesh.resource_path
	if path.is_empty():
		return ""
	if "::" in path:
		var sub := path.get_slice("::", 1)
		var parent_uid := ResourceLoader.get_resource_uid(path.get_slice("::", 0))
		if sub.is_empty() or parent_uid < 0:
			return ""
		return "mesh_" + ("%s/%s" % [parent_uid, sub]).sha256_text()
	var uid := ResourceLoader.get_resource_uid(path)
	return "mesh_" + str(uid) if uid >= 0 else ""


static func _index(scene: Node, inventory: Dictionary = {}) -> Dictionary:
	var rows := {}
	if not is_instance_valid(scene) or scene.scene_file_path.is_empty():
		return rows
	var path := scene.scene_file_path
	var uid := ResourceLoader.get_resource_uid(path)
	if uid < 0:
		return rows
	var saved := ResourceLoader.load(path, "PackedScene", ResourceLoader.CACHE_MODE_IGNORE) as PackedScene
	if saved == null:
		return rows
	# Godot 4.6 PackedScene keeps node_ids parallel to SceneState. Earlier
	# formats have no persistent placement identity. Never fall back to names.
	var state := saved.get_state()
	var bundled = saved.get("_bundled")
	if not bundled is Dictionary:
		return rows
	var ids = bundled.get("node_ids")
	if not ids is PackedInt32Array or ids.size() != state.get_node_count():
		return rows
	var seen := {}
	for id in ids:
		if id <= 0 or seen.has(id):
			inventory["ambiguous"] = true
		seen[id] = not seen.has(id)
		inventory["godot_%s_%s" % [uid, id]] = true
	if not inventory.has("ambiguous") and not ids.is_empty():
		inventory["uid"] = uid
	for index in ids.size():
		var id: int = ids[index]
		if id <= 0 or not seen[id]:
			continue
		var node := scene.get_node_or_null(state.get_node_path(index))
		if node == null:
			continue
		var parent := node.get_parent()
		var nested := false
		while parent != null and parent != scene and node != scene:
			if not parent.scene_file_path.is_empty():
				nested = true
				break
			parent = parent.get_parent()
		if nested:
			continue
		if (node != scene and not node.scene_file_path.is_empty()) or node is MeshInstance3D:
			rows["godot_%s_%s" % [uid, id]] = weakref(node)
	return rows


static func _read(scene: Node, object: String, handle: WeakRef) -> Array[Dictionary]:
	var rows: Array[Dictionary] = []
	var root := handle.get_ref() as Node
	if root == null or root.is_queued_for_deletion() or not root.is_inside_tree():
		return rows
	var grouped := root != scene and not root.scene_file_path.is_empty()
	var parts: Array[Node] = []
	if root is MeshInstance3D:
		parts.append(root)
	if grouped:
		parts.append_array(root.find_children("*", "MeshInstance3D", true, false))
	var t := (root as Node3D).global_transform if root is Node3D else Transform3D.IDENTITY
	var x := t.basis.x
	var y := t.basis.y
	var z := t.basis.z
	var p := t.origin
	for part in parts:
		var node := part as MeshInstance3D
		if node.mesh == null or node.is_queued_for_deletion() or not _native(node, scene):
			continue
		var asset := _asset(node.mesh)
		if asset.is_empty():
			return []
		var row := placement(node, scene, object, asset)
		if row.is_empty():
			return []
		if grouped:
			row.name = String(root.name)
			row.group = object
			row.component = "part%d" % rows.size()
			row.groupWorld = [x.x,-x.y,-x.z,0, -y.x,y.y,y.z,0, -z.x,z.y,z.z,0, -p.x,p.y,p.z,1]
		rows.append(row)
	if grouped:
		for row in rows:
			row.groupCount = rows.size()
	return rows


static func collect(scene: Node) -> Array[Dictionary]:
	var rows: Array[Dictionary] = []
	var nodes := _index(scene)
	for object in nodes:
		rows.append_array(_read(scene, object, nodes[object]))
	return rows


func saved(scene: Node) -> void:
	if not offered or native_path != scene.scene_file_path:
		return
	# Keep live handles, so unsaved transforms can update without ever
	# attributing a replacement at the same path to the old placement.
	if source_scene == null or source_scene.get_ref() != scene:
		observed.clear()
		deleted.clear()
		source_scene = weakref(scene)
	var inventory := {}
	bindings = _index(scene, inventory)
	indexed = true
	if not inventory.has("uid"):
		deleted.clear()
		return
	# A saved scene supplies all node IDs, even for hidden and unsupported
	# nodes. Require a native removal from this same live tree as well.
	for object in observed.keys():
		var entry: Dictionary = observed[object]
		if inventory.has(object):
			deleted.erase(object)
			continue
		if not object.begins_with("godot_%s_" % inventory.uid):
			deleted.erase(object)
			continue
		var node: Node = entry.handle.get_ref()
		if node != null and (node.is_inside_tree() or node.get_parent() != null):
			deleted.erase(object)
			continue
		deleted[object] = entry.target


func _document(scene: Node, capture := {}) -> PackedByteArray:
	var confirmed := []
	for object in deleted.keys():
		var node: Node = observed[object].handle.get_ref()
		if node == null or (not node.is_inside_tree() and node.get_parent() == null):
			confirmed.append(deleted[object])
		else:
			deleted.erase(object)
	var result := ('{"complete":false,"deleted":' + JSON.stringify(confirmed) + ',"rows":[').to_utf8_buffer()
	if result.size() + 2 > LIMIT:
		return PackedByteArray()
	capture.deleted = confirmed
	capture.groups = {}
	var count := 0
	for object in bindings:
		var rows := _read(scene, object, bindings[object])
		if rows.is_empty() or count + rows.size() > 65536:
			continue
		var bytes := PackedByteArray()
		for row in rows:
			if count or not bytes.is_empty():
				bytes.append(44)
			bytes.append_array(JSON.stringify(row, "", false, true).to_utf8_buffer())
			if result.size() + bytes.size() + 2 > LIMIT:
				break
		if result.size() + bytes.size() + 2 > LIMIT:
			continue
		if observed.has(object) or observed.size() < 32768:
			var grouped := rows[0].has("group")
			observed[object] = {"handle":bindings[object],
				"target":{"object":object, "component":"instance1544" if grouped else "mesh", "asset":object if grouped else rows[0].asset}}
		capture.groups[object] = bytes.slice(1) if count else bytes
		result.append_array(bytes)
		count += rows.size()
	result.append_array("]}".to_utf8_buffer())
	return result


# Capture before applying the peer scene. A dirty first connection must
# wait for a save instead of exporting unsaved edits.
func begin(scene: Node, pair: String) -> void:
	scope = pair
	paired_scene = weakref(scene)
	save_mode = false
	request = ""
	last_request = ""
	in_flight = {}
	payload.clear()
	if native_path.is_empty() or source_scene != null and source_scene.get_ref() == scene:
		return
	if Engine.is_editor_hint() and (not EditorInterface.has_method("get_unsaved_scenes") or native_path in EditorInterface.call("get_unsaved_scenes")):
		return
	freeze(scene)


func freeze(scene: Node) -> bool:
	saved(scene)
	var capture := {}
	if _document(scene, capture).is_empty() or capture == frozen:
		return false
	frozen = capture
	return true


func acknowledge(ticket) -> void:
	if save_mode and not epoch.is_empty() and ticket == request and ticket == last_request:
		acknowledged = in_flight
		acknowledged_epoch = epoch


func _delta() -> PackedByteArray:
	var baseline := acknowledged if epoch == acknowledged_epoch else {}
	var old_groups: Dictionary = baseline.get("groups", {})
	var groups: Dictionary = frozen.get("groups", {})
	var removed := []
	var prior := {}
	for target in baseline.get("deleted", []):
		prior[target.object] = target
	for target in frozen.get("deleted", []):
		if prior.get(target.object) != target:
			removed.append(target)
	var result := ('{"complete":false,"deleted":' + JSON.stringify(removed) + ',"rows":[').to_utf8_buffer()
	for object in groups:
		if old_groups.get(object) == groups[object]:
			continue
		if result[-1] != 91:
			result.append(44)
		result.append_array(groups[object])
	result.append_array("]}".to_utf8_buffer())
	return result


func _current(client) -> bool:
	var scene: Node = client.scene_parent
	if not offered or not client.connected() or not client._synced or client._stage != null:
		return false
	if not is_instance_valid(scene) or not scene.is_inside_tree() or scene.is_queued_for_deletion():
		return false
	if native_path != scene.scene_file_path or not (save_mode and native_path.is_empty() or FileAccess.file_exists(native_path)):
		return false
	if Engine.is_editor_hint() and EditorInterface.get_edited_scene_root() != scene:
		return false
	var root: Node = client.applier.root
	return is_instance_valid(root) and root.get_parent() == scene and root.get_meta(Sync.SCOPE, "") == client.project.pair


func poll(client, j: Dictionary) -> bool:
	if not client.project.scoped(j) or not client.project.session(j, client.binding):
		return true
	if not _current(client):
		payload.clear()
		return true
	if not Sync.decimal(j.get("request")) or not client._integer(j.get("offset"), 0, LIMIT - 1):
		return true
	if j.offset == 0:
		if not Sync.newer(j.request, request):
			return true
		request = j.request
		offset = 0
		payload.clear()
		if save_mode:
			in_flight = frozen
			payload = _delta()
		else:
			if not indexed:
				if Engine.is_editor_hint() and EditorInterface.has_method("get_unsaved_scenes") and native_path in EditorInterface.call("get_unsaved_scenes"):
					return true
				saved(client.scene_parent)
			if source_scene == null or source_scene.get_ref() != client.scene_parent:
				return true
			payload = _document(client.scene_parent)
	if request != j.request or offset != j.offset or payload.is_empty():
		return true
	for part in GRANT:
		var end := mini(offset + CHUNK, payload.size())
		var frame := {"t":"referenceChunk127", "peer":j.peer, "session":j.session,
			"request":request, "offset":offset, "total":payload.size(),
			"data":Marshalls.raw_to_base64(payload.slice(offset, end))}
		if client._receipts.size() > 61440 or not client._catalog_send(frame):
			return false
		offset = end
		if offset == payload.size():
			last_request = request
			payload.clear()
			break
	return true
