# SPDX-License-Identifier: GPL-2.0-or-later
@tool
extends RefCounted
## Explicit, scene-local outbound staging. Never observe or apply inbound edits.
## The receiver supplies live ownership and field revisions, never node metadata
## copied by Duplicate. The session owns sequence allocation and acknowledgments.

var _root: Node
var _project: String
var _origin: String
var _lookup: Callable
var _epoch := 0
var _pending: Dictionary = {}


func ll125_reset() -> void:
	_epoch += 1
	_pending = {}
	_root = null
	_lookup = Callable()


func configure(root: Node, project: String, origin: String, lookup: Callable, enabled: bool) -> void:
	ll125_reset()
	if not enabled or not is_instance_valid(root) or not lookup.is_valid():
		return
	if not _token(project) or not _matches(origin, "^[a-zA-Z0-9._:-]{1,64}\\z"):
		return
	_root = root
	_project = project
	_origin = origin
	_lookup = lookup


func ll125_features(_renderer: String) -> Dictionary:
	return {"edits": 1} if is_instance_valid(_root) and _lookup.is_valid() else {}


func ll125_receive(_applier, _j: Dictionary, _bin: PackedByteArray) -> void:
	pass


static func _matches(value: Variant, pattern: String) -> bool:
	return value is String and RegEx.create_from_string(pattern).search(value) != null


static func _token(value: Variant) -> bool:
	return _matches(value, "^[a-zA-Z0-9_-]{1,128}\\z")


static func _positive(value: Variant) -> bool:
	return _matches(value, "^[1-9][0-9]{0,19}\\z") and (
		value.length() < 20 or value <= "18446744073709551615"
	)


func _binding(node: Node) -> Dictionary:
	var record: Variant = _lookup.call(node)
	if not record is Dictionary or not is_same(record.get("editable"), true):
		return {}
	var key: Variant = record.get("target")
	if not key is String or key.length() > 518:
		return {}
	var parts: PackedStringArray = key.split("/")
	if parts.size() != 5 or parts[0] != "v1" or parts[1] != _project:
		return {}
	if not _token(parts[2]) or not _token(parts[3]) or not _token(parts[4]):
		return {}
	return record


static func _trs(node: Node3D) -> String:
	# Inverse of link_applier._set_trs. Reject lossy shear and singular bases.
	if node.top_level or not node.transform.is_finite() or node.basis.determinant() == 0:
		return ""
	var p := node.position
	var q := node.quaternion
	var s := node.scale
	if not q.is_normalized() or not s.is_finite():
		return ""
	if not (Basis(q) * Basis.from_scale(s)).is_equal_approx(node.basis):
		return ""
	return JSON.stringify([p.x, p.y, p.z, q.x, q.y, q.z, q.w, s.x, s.y, s.z], "", true, true)


func _snapshot(node: Node3D, field: String) -> Dictionary:
	if not is_instance_valid(_root) or not _lookup.is_valid() or not is_instance_valid(node):
		return {}
	if not node.is_inside_tree() or node.owner != _root or not _root.is_ancestor_of(node):
		return {}
	var ancestor := node.get_parent()
	while ancestor != _root:
		if ancestor.is_queued_for_deletion() or not ancestor.scene_file_path.is_empty():
			return {}
		ancestor = ancestor.get_parent()
	if node.is_queued_for_deletion() or _root.is_queued_for_deletion():
		return {}
	if not node.scene_file_path.is_empty():
		return {}
	var record := _binding(node)
	var bases: Variant = record.get("bases")
	if not bases is Dictionary or not _positive(bases.get(field)):
		return {}
	var parent_key := ""
	if field in ["transform", "hierarchy"]:
		var parent := _binding(node.get_parent())
		if parent.is_empty() or parent.target == record.target:
			return {}
		parent_key = parent.target
	var value := ""
	match field:
		"transform":
			if record.get("parent") != parent_key:
				return {}
			value = _trs(node)
		"hierarchy":
			if str(node.name).length() > 255:
				return {}
			value = JSON.stringify({"name": str(node.name), "parent": parent_key})
		"material":
			if _token(record.get("material")):
				value = record.material
	if value.is_empty():
		return {}
	return {
		"parent_key": parent_key, "id": node.get_instance_id(), "parent": node.get_parent().get_instance_id(),
		"path": _root.get_path_to(node), "owner": node.get_path_to(_root),
		"change": {"target": record.target, "base": bases[field], "field": field, "value": value}
	}


func stage(node: Node3D, field: String, sequence: String, history: Object) -> bool:
	if not _pending.is_empty() or not _positive(sequence) or not is_instance_valid(history):
		return false
	var snapshot := _snapshot(node, field)
	if snapshot.is_empty():
		return false
	# EditorUndoRedoManager with explicit scene context. Never mutate the node.
	_epoch += 1
	history.create_action("Stage Blendity return edit", UndoRedo.MERGE_DISABLE, _root)
	history.add_do_method(self, "_restore", _epoch, snapshot, sequence)
	history.add_undo_method(self, "_cancel", _epoch)
	history.commit_action()
	return not _pending.is_empty()


func _cancel(epoch: int) -> void:
	if epoch == _epoch:
		_pending = {}


func _current(snapshot: Dictionary) -> bool:
	var node := instance_from_id(snapshot.id) as Node3D
	return is_instance_valid(node) and _snapshot(node, snapshot.change.field) == snapshot


func _restore(epoch: int, snapshot: Dictionary, sequence: String) -> void:
	if epoch == _epoch and _current(snapshot):
		_pending = {"snapshot": snapshot, "sequence": sequence}


func take() -> Dictionary:
	if _pending.is_empty():
		return {}
	var entry := _pending
	_pending = {}
	_epoch += 1 # Undo and redo of consumed history cannot retransmit.
	if not _current(entry.snapshot):
		return {}
	return {
		"kind": "proposal", "version": 1, "project": _project, "origin": _origin,
		"sequence": entry.sequence, "changes": [entry.snapshot.change.duplicate()]
	}
