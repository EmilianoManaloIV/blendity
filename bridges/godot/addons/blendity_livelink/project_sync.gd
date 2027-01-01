# SPDX-License-Identifier: GPL-2.0-or-later
# Paired sockets only. The local project selects the scope before hello.
extends RefCounted

const PAIR := "blendity/sync/pair126"
const ARCHIVE := "blendity/sync/archive126"
const SCOPE := "blendity_pair126"
const RECORDS := "blendity_revisions126"
const INVENTORY := "blendity_inventory126"
const Display := preload("project_display.gd")
const MODES := ["protect", "automatic", "two_way"]

var pair := ""
var mode := ""
var display := Display.new()
var rejected_final := false


static func token(value) -> bool:
	if not value is String or value.is_empty() or value.length() > 128:
		return false
	for c in value:
		if not (c in "_-" or c >= "0" and c <= "9" or c >= "a" and c <= "z" or c >= "A" and c <= "Z"):
			return false
	return true


static func decimal(value, limit := "18446744073709551615") -> bool:
	if not value is String or value.is_empty() or value[0] == "0" or value.length() > limit.length():
		return false
	for c in value:
		if c < "0" or c > "9":
			return false
	return value.length() < limit.length() or value <= limit


static func newer(a: String, b: String) -> bool:
	return a.length() > b.length() or a.length() == b.length() and a > b


func configure() -> bool:
	pair = ""
	var local = ProjectSettings.get_setting(PAIR, "")
	if not local is String:
		return false
	if local.is_empty():
		return true
	var parts: PackedStringArray = local.split("/")
	if parts.size() != 3 or not token(parts[0]) or not token(parts[1]) or not token(parts[2]):
		return false
	pair = local
	return true


func scoped(j: Dictionary) -> bool:
	var parts := pair.split("/")
	return parts.size() == 3 and j.get("project") == parts[0] and j.get("branch") == parts[1] and j.get("scene") == parts[2]


func session(j: Dictionary, binding: Dictionary) -> bool:
	return not binding.is_empty() and binding.scene == pair.get_slice("/", 2) and j.get("peer") == binding.peer and j.get("session") == binding.session


func start(j: Dictionary, binding: Dictionary, a) -> bool:
	if not mode.is_empty() or not scoped(j) or not session(j, binding) or j.get("mode") not in MODES:
		return false
	if a.root.get_meta(SCOPE, "") != pair and (a.root.has_meta(SCOPE) or a.root.get_child_count() > 0):
		return false
	mode = j.mode
	return true


static func owned(a, id: int) -> bool:
	var n = a.objects.get(id)
	return is_instance_valid(n) and a.root.is_ancestor_of(n) and n.get_meta("blendity_id", 0) == id and n.get_meta(SCOPE, "") == a.root.get_meta(SCOPE, "-")


static func deleted(a, id: int) -> bool:
	return a.root.get_meta(RECORDS, {}).get(str(id), {}).get("deleted", false)


func prepare(old, fresh) -> bool:
	# Refuse ambiguous adoptions before touching the committed scene.
	var excluded: Dictionary = old.root.get_meta(UNLINKED, {})
	for owner in fresh.root.get_meta(PRESENT, {}).keys():
		# Discard only detached sender staging data before any artist
		# resources or native children have been transferred.
		if excluded.has(owner) or deleted(old, int(owner)):
			fresh._remove(int(owner))
			var present: Dictionary = fresh.root.get_meta(PRESENT, {})
			present.erase(owner)
			fresh.root.set_meta(PRESENT, present)
	fresh.root.set_meta(UNLINKED, excluded)
	var count := 0
	for child in old.root.find_children("*", "", true, false):
		if child.has_meta("blendity_id"):
			count += 1
	for id in old.objects.keys():
		if not is_instance_valid(old.objects[id]):
			old.objects.erase(id)
	if count != old.objects.size():
		return false
	for id in old.objects:
		if not owned(old, id):
			return false
	for id in fresh.objects:
		fresh.objects[id].set_meta(SCOPE, pair)
	fresh.root.set_meta(SCOPE, pair)
	for key in [RECORDS, INVENTORY, "blendity_files1317"]:
		if old.root.has_meta(key):
			fresh.root.set_meta(key, old.root.get_meta(key))
	# Preserve missing native subtrees. Separate surviving descendants so
	# transfer_local can move their artist choices to their replacements.
	for id in old.objects:
		var n: Node = old.objects[id]
		var parent = n.get_parent()
		if fresh.objects.has(id) and parent.has_meta("blendity_id") and not fresh.objects.has(parent.get_meta("blendity_id")):
			n.reparent(old.root)
	var incoming: Dictionary = fresh.objects.duplicate()
	for id in old.objects.keys():
		if incoming.has(id):
			continue
		var n: Node3D = old.objects[id]
		var parent := n.get_parent()
		if parent == old.root or incoming.has(parent.get_meta("blendity_id", 0)):
			var placement: Transform3D = old.root.global_transform.affine_inverse() * n.global_transform
			n.reparent(fresh.root, false)
			n.transform = placement
		fresh.objects[id] = n
		fresh.kinds[id] = old.kinds[id]
		note_owner(fresh, id)
		old.objects.erase(id)
	return true


func inventory(j: Dictionary, a) -> bool:
	if not scoped(j) or j.get("mode") != mode or not decimal(j.get("revision")):
		return false
	var last: Dictionary = a.root.get_meta(INVENTORY, {})
	if not newer(j.revision, last.get("revision", "")) or not j.get("objects") is Array or j.objects.size() > 100000:
		return false
	var source := {}
	for owner in j.objects:
		if not decimal(owner, "9007199254740991") or source.has(owner):
			return false
		source[owner] = true
	var missing := []
	var retained := []
	for owner in source:
		if not owned(a, int(owner)) or deleted(a, int(owner)):
			missing.append(owner)
	for id in a.objects:
		if owned(a, id) and not source.has(str(id)):
			retained.append(str(id))
	a.root.set_meta(INVENTORY, {"revision":j.revision, "objects":source, "missing":missing, "retained":retained})
	return true


func _control(j: Dictionary, a, id: int, record: Dictionary) -> bool:
	var r: Dictionary = j.revision126
	var remove: bool = r.op == "delete"
	if j.get("mode") != mode or j.get("id") != id or r.asset != "" or r.component != "root":
		return false
	if j.get("t") != ("delete" if remove else "restore126") or not newer(r.revision, record.get("high", "")):
		return false
	if not remove and not record.get("deleted", false):
		return false
	display.clear(id)
	if owned(a, id):
		var n: Node3D = a.objects[id]
		if remove:
			# Never hide an artist subtree, fitted physics or a local override.
			if mode != "protect" and is_same(ProjectSettings.get_setting(ARCHIVE, false), true) and n is MeshInstance3D and n.visible and n.get_child_count() == 0 and n.mesh != null and n.mesh == a.managed_meshes.get(id) and not n.get_meta("blendity_override", false) and n.material_override == null and n.material_overlay == null and a._local_choices(n).is_empty():
				n.visible = false
				n.set_meta("blendity_archived126", true)
		elif n.has_meta("blendity_archived126"):
			n.visible = true
			n.remove_meta("blendity_archived126")
	record.clear()
	record.deleted = remove
	record.barrier = r.revision
	return true


func apply(j: Dictionary, bin: PackedByteArray, a) -> bool:
	rejected_final = false
	var r = j.get("revision126")
	if not r is Dictionary or r.get("type") != "revision126" or not scoped(r) or not decimal(r.get("object"), "9007199254740991"):
		return false
	if not decimal(r.get("revision")) or not token(r.get("component")) or not r.get("asset") is String:
		return false
	var id := int(r.object)
	var records: Dictionary = a.root.get_meta(RECORDS, {})
	var record: Dictionary = records.get(r.object, {})
	var streams: Dictionary = record.get("streams", {})
	var previous: Dictionary = streams.get(r.component, {})
	if r.get("op") in ["delete", "restore"]:
		if not bin.is_empty() or not _control(j, a, id, record):
			return false
	else:
		var guarded: bool = is_same(j.get("guard127"), true) and is_same(j.get("history127"), true) and r.get("op") == "final" and r.component == "mesh" and r.asset == "" and j.get("id") == id
		if r.get("op") not in ["preview", "final", "cancel"] or record.get("deleted", false):
			return false
		if not guarded and not owned(a, id):
			return false
		if guarded and previous.get("revision") == r.revision and previous.get("op") == "rejected":
			rejected_final = true
			return false
		if not newer(r.revision, record.get("barrier", "")):
			return false
		var advance: bool = previous.get("revision") == r.revision and previous.get("op") == "preview" and previous.get("asset") == r.asset
		if not newer(r.revision, previous.get("revision", "")) and not (advance and r.op != "preview"):
			return false
		var receipts: Dictionary = record.get("receipts", {})
		if receipts.has(r.revision) and not advance:
			return false
		if guarded:
			# Check live ownership again before allowing the final to touch the mesh.
			var n = a.objects.get(id)
			if not owned(a, id) or not n is MeshInstance3D or not a.geometry.allows_preview(a, n, j):
				rejected_final = true
			elif not display.receive(a, id, j, bin):
				rejected_final = true
		elif r.op == "cancel":
			if not advance or not bin.is_empty():
				return false
			display.clear(id)
		elif not display.receive(a, id, j, bin):
			return false
		if j.has("history127") and is_same(j.get("prepare127"), true):
			return true
		streams[r.component] = {"revision":r.revision, "asset":r.asset, "op":"rejected" if rejected_final else r.op}
		record.streams = streams
		receipts[r.revision] = true
		record.receipts = receipts
	if newer(r.revision, record.get("high", "")):
		record.high = r.revision
	records[r.object] = record
	a.root.set_meta(RECORDS, records)
	return not rejected_final


# Native presence is independent of the sender inventory. In particular an
# unobserved source object is never evidence of a local user deletion.
const PRESENT := "blendity_present126"
const UNLINKED := "blendity_unlinked126"
const AUTO := "blendity/sync/automatic_restore126"


static func note_owner(a, id: int) -> void:
	var present: Dictionary = a.root.get_meta(PRESENT, {})
	present[str(id)] = true
	a.root.set_meta(PRESENT, present)


static func missing_local(a) -> Array:
	var missing := []
	if a == null or not is_instance_valid(a.root) or not a.root.has_meta(SCOPE):
		return missing
	for owner in a.root.get_meta(PRESENT, {}):
		if not deleted(a, int(owner)) and not owned(a, int(owner)):
			missing.append(owner)
	return missing


static func resolve_local(a, expected: Array, unlink: bool) -> bool:
	if expected.is_empty() or missing_local(a) != expected or a.root.get_meta(SCOPE) != ProjectSettings.get_setting(PAIR, ""):
		return false
	var present: Dictionary = a.root.get_meta(PRESENT)
	var excluded: Dictionary = a.root.get_meta(UNLINKED, {})
	for owner in expected:
		present.erase(owner)
		if unlink:
			excluded[owner] = true
	a.root.set_meta(PRESENT, present)
	a.root.set_meta(UNLINKED, excluded)
	return true


func automatic() -> bool:
	return mode == "automatic" and is_same(ProjectSettings.get_setting(AUTO, false), true)
