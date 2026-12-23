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


static func number(value, minimum: int, maximum: int) -> bool:
	return (value is int or value is float) and value >= minimum and value <= maximum and value == int(value)


static func identifier(value) -> bool:
	return value is String and value.length() <= 19 and value.is_valid_int() and int(value) > 0 and str(int(value)) == value


func reset() -> void:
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
	if rev < previous or (rev == previous and not pending.has(key)):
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
		changes = atlas.prepare(applier, result, assets.owners)
	if changes.is_empty():
		return receipt
	if not _swap(changes.rows, true):
		return receipt
	if receipt.feature == "assets":
		assets.commit(changes)
	else:
		atlas.commit(changes)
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
	for row in rows:
		var state: Dictionary = row.after if forward else row.before
		var node: MeshInstance3D = row.node
		node.mesh = state.mesh
		node.material_override = state.override
		for index in state.materials.size():
			node.set_surface_override_material(index, state.materials[index])
	return true


# A previously confirmed chart can no longer attest to the current picture.
# Return to live materials before a legacy rebuild touches the preview mesh.
func changed() -> void:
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
