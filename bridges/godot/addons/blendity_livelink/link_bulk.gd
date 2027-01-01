# SPDX-License-Identifier: GPL-2.0-or-later
@tool
extends RefCounted

const Assets := preload("bulk_assets.gd")
const Atlas := preload("bulk_atlas.gd")
const MAX_BYTES := 64 << 20
const MAX_CHUNK := 65536
var assets := Assets.new()
var atlas := Atlas.new()
var pending := {}
var latest := {}
var reserved := 0
var worker: Thread
var active := {}
var cancelled := Semaphore.new()
var history: Object
var invalidated := false
var dirty := false
var project
var committed := ""
var content := ""


static func number(value, minimum: int, maximum: int) -> bool:
	return (value is int or value is float) and value >= minimum and value <= maximum and value == int(value)


static func identifier(value) -> bool:
	return value is String and value.length() <= 19 and value.is_valid_int() and int(value) > 0 and str(int(value)) == value


func reset() -> void:
	committed = ""
	content = ""
	pending.clear()
	latest.clear()
	reserved = 0
	if worker != null:
		cancelled.post()
		worker.wait_to_finish()
		worker = null
	active.clear()
	assets = Assets.new()
	atlas = Atlas.new()
	cancelled = Semaphore.new()
	invalidated = false
	dirty = false


func _drop(key: String) -> void:
	if pending.has(key):
		reserved -= pending[key].total
		pending.erase(key)


static func _unpack(codec, raw: int, bytes: PackedByteArray) -> PackedByteArray:
	if codec == "raw" and bytes.size() == raw:
		return bytes
	var output := PackedByteArray()
	if codec != "rle" or bytes.size() >= raw or bytes.size() % 2 != 0:
		return output
	output.resize(raw)
	var pos := 0
	for at in range(0, bytes.size(), 2):
		var count := bytes[at]
		if count == 0 or pos + count > raw:
			return PackedByteArray()
		for i in count:
			output[pos + i] = bytes[at + 1]
		pos += count
	return output if pos == raw else PackedByteArray()


# The outer binding is checked by Client. A receipt is returned only for a
# terminal result. Reject once per revision, even if its tail is still queued.
func chunk(j: Dictionary, bytes: PackedByteArray) -> Dictionary:
	var key = j.get("key")
	if not key is String or not identifier(j.get("rev")):
		return {}
	var owner: String = key.trim_prefix("assets/")
	var feature := "assets"
	if key == "atlas":
		owner = "0"
		feature = "atlas"
	elif not key.begins_with("assets/") or not identifier(owner):
		return {}
	var rev := int(j.rev)
	var previous: int = latest.get(key, 0)
	var replay: bool = key == "atlas" and j.rev == committed and content != ""
	if rev < previous or (rev == previous and not pending.has(key) and not replay):
		if key == "atlas" and j.get("offset") == 0:
			return {"feature":feature, "owner":owner, "revision":j.rev, "applied":false}
		return {}
	if previous == 0 and latest.size() >= 100001:
		return {}
	if rev > previous:
		_drop(key)
		latest[key] = rev
	var receipt := {"feature":feature, "owner":owner, "revision":j.rev, "applied":false}
	if key == "atlas" and not pending.has(key):
		dirty = false
	if not _append(j, bytes):
		_drop(key)
		return receipt
	var job: Dictionary = pending[key]
	if job.data.size() < job.total:
		return {}
	_drop(key)
	if key == "atlas" and dirty:
		return receipt
	active = receipt
	worker = Thread.new()
	if worker.start(_decode.bind(job, j, receipt.duplicate())) != OK:
		worker = null
		active = {}
		return receipt
	return {}


func _append(j: Dictionary, bytes: PackedByteArray) -> bool:
	if not number(j.get("total"), 1, MAX_BYTES) or not number(j.get("raw"), 1, MAX_CHUNK):
		return false
	if not number(j.get("crc"), 0, 4294967295) or not number(j.get("offset"), 0, int(j.total)):
		return false
	if j.offset + j.raw > j.total or j.get("bin") != bytes.size():
		return false
	if not pending.has(j.key):
		if j.offset != 0 or pending.size() >= 64 or reserved + j.total > MAX_BYTES:
			return false
		pending[j.key] = {"total":int(j.total), "crc":int(j.crc), "data":PackedByteArray()}
		reserved += int(j.total)
	var job: Dictionary = pending[j.key]
	if j.offset != job.data.size() or j.total != job.total or j.crc != job.crc:
		return false
	var raw := _unpack(j.get("codec"), int(j.raw), bytes)
	if raw.is_empty():
		return false
	job.data.append_array(raw)
	return true


func _crc(data: PackedByteArray) -> int:
	var table := PackedInt64Array()
	for i in 256:
		var value := i
		for bit in 8:
			value = (value >> 1) ^ (0xedb88320 if value & 1 else 0)
		table.append(value)
	var crc := 0xffffffff
	for i in data.size():
		if i % 65536 == 0 and cancelled.try_wait():
			return -1
		crc = (crc >> 8) ^ table[(crc ^ data[i]) & 255]
	return crc ^ 0xffffffff


func _decode(job: Dictionary, frame: Dictionary, receipt: Dictionary) -> Dictionary:
	var data: PackedByteArray = job.data
	if _crc(data) != job.crc:
		return {}
	var nl := data.find(10)
	if nl <= 0 or nl > 1048576:
		return {}
	var text := data.slice(0, nl).get_string_from_utf8()
	var j = JSON.parse_string(text)
	if not j is Dictionary or not j.get("body") is Dictionary or j.has("bin"):
		return {}
	if not preload("link_stream.gd")._valid_envelope(text, j, true):
		return {}
	for field in ["session", "scene", "peer"]:
		if frame[field] != j.get(field):
			return {}
	for field in ["revision", "owner", "feature"]:
		if receipt[field] != j.get(field):
			return {}
	if j.get("v") != 1 or j.get("version") != 1 or j.get("t") != "ll125_" + receipt.feature:
		return {}
	if receipt.feature == "assets":
		return j if nl + 1 == data.size() and data.size() <= MAX_CHUNK else {}
	return atlas.decode(j.body, data, nl + 1, cancelled)


func finish(applier) -> Dictionary:
	if worker == null or worker.is_alive():
		return {}
	var result = worker.wait_to_finish()
	worker = null
	var receipt := active
	active = {}
	if not result is Dictionary or result.is_empty() or invalidated:
		return receipt
	var changes := {}
	if receipt.feature == "assets":
		changes = assets.prepare(applier, result, atlas.owners)
	else:
		if receipt.revision == committed:
			receipt.applied = content != "" and content == result.get("content")
			return receipt
		if project != null:
			if not result.has("content"):
				return receipt
			for token in result.bindings:
				if not project.owned(applier, int(token)) or project.deleted(applier, int(token)):
					return receipt
		changes = atlas.prepare(applier, result, assets.owners)
	if changes.is_empty():
		return receipt
	if not _swap(changes.rows, true):
		return receipt
	if receipt.feature == "assets":
		assets.commit(changes)
	else:
		atlas.commit(changes)
		committed = receipt.revision
		content = result.get("content", "")
	receipt.applied = true
	if history != null and applier.owner_node != null and not changes.rows.is_empty():
		history.create_action("Apply Blendity " + receipt.feature, UndoRedo.MERGE_DISABLE, applier.owner_node)
		history.add_do_method(self, "_restore", changes.rows, true)
		history.add_undo_method(self, "_restore", changes.rows, false)
		history.commit_action(false)
	return receipt


# An undo changes the confirmed baseline. Stop accepting deltas until reconnect.
func _restore(rows: Array, forward: bool) -> void:
	if _swap(rows, forward):
		invalidated = true


static func _swap(rows: Array, forward: bool) -> bool:
	for row in rows:
		if not is_instance_valid(row.node) or not Assets.matches(row.node, row.before if forward else row.after):
			return false
	var installed := []
	for row in rows:
		var state: Dictionary = row.after if forward else row.before
		_install(row.node, state)
		installed.append(row)
		if not Assets.matches(row.node, state):
			installed.reverse()
			for undo in installed:
				if is_instance_valid(undo.node):
					_install(undo.node, undo.before if forward else undo.after)
			return false
	return true


static func _install(node: MeshInstance3D, state: Dictionary) -> void:
	node.mesh = state.mesh
	node.material_override = state.override
	for index in state.materials.size():
		node.set_surface_override_material(index, state.materials[index])


# Atlas charts replace the displayed mesh. Validate the whole shared group
# and lend its original resources to the paired ownership checks for one call.
func apply_paired_mesh(sync, a, j: Dictionary, bin: PackedByteArray) -> bool:
	var id := int(j.id)
	var key: String = a.geometry.key_for(j, 0)
	var group: Dictionary = a.geometry.followers.get(key, {})
	var rows := []
	var original := {}
	# If a local change prevents the swap, a guarded restore needs a refusal
	# receipt. ProjectSync.apply resets this flag as soon as it takes over.
	sync.rejected_final = is_same(j.get("guard127"), true) and is_same(j.get("history127"), true) \
			and j.revision126 is Dictionary and j.revision126.get("op") == "final"
	var affected := group.keys()
	if not group.has(id):
		affected.append(id)
	for owner in affected:
		if not atlas.owners.has(owner):
			continue
		var row: Dictionary = atlas.owners[owner]
		if not is_instance_valid(row.node) or a.objects.get(owner) != row.node or not a.meshes.has(owner):
			return false
		if row.node.material_overlay or row.node.get_meta("blendity_override", false):
			return false
		rows.append({"node":row.node, "before":row.after, "after":row.base})
		original[owner] = a.meshes[owner].static_key
	if rows.is_empty():
		return sync.apply(j, bin, a)
	if not _swap(rows, true):
		return false
	var accepted: bool = sync.apply(j, bin, a)
	for owner in original:
		if not a.meshes.has(owner) or a.meshes[owner].static_key != original[owner]:
			changed()
			return accepted
	if not _swap(rows, false):
		changed()
	return accepted


# A previously confirmed chart can no longer attest to the current picture.
# Return to live materials before a legacy rebuild touches the preview mesh.
func changed() -> void:
	content = ""
	dirty = true
	for row in atlas.owners.values():
		if not is_instance_valid(row.node):
			continue
		var node: MeshInstance3D = row.node
		if node.mesh == row.after.mesh:
			node.mesh = row.base.mesh
		if node.material_override == row.after.override:
			node.material_override = row.base.override
	atlas.owners.clear()
	# Keep confirmed wire identities until explicitly cleared or disconnected.
