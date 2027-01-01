# SPDX-License-Identifier: GPL-2.0-or-later
# Private, single-owner final payloads only. No res:// references, ResourceLoader
# paths, shared material files or sender-supplied filenames enter this store.
extends RefCounted

const Sync := preload("project_sync.gd")
const FILES := "blendity_files1317"
const EXPIRE := "blendity/sync/expire126"
const DAYS := "blendity/sync/retention_days"
const TYPES := ["Meshes", "Textures/Color", "Textures/Normal", "Textures/Masks"]
const LIMIT := 16777216

var ready := {}
var pending := {}
var pending_bytes := 0
var days := 7
var policy := ""
var native_scene := ""
var local_days: Variant
var destination := "godot_" + ProjectSettings.globalize_path("res://").sha256_text().left(32)


static func _days(value) -> bool:
	return (value is float or value is int) and value >= 0 and value <= 2147483647 and int(value) == value


static func unique(a) -> bool:
	var seen := {}
	for n in a.root.find_children("*", "", true, false):
		if not n.has_meta("blendity_id"):
			continue
		var id = n.get_meta("blendity_id")
		if not id is int or seen.has(id) or a.objects.get(id) != n or not Sync.owned(a, id):
			return false
		seen[id] = true
	return seen.size() == a.objects.size()


func current(client) -> bool:
	var a = client.applier
	if ready.is_empty() or not client.connected() or not client._synced or client._stage != null or not is_instance_valid(client.scene_parent):
		return false
	if client.peer != null and client.peer.get_status() != StreamPeerTCP.STATUS_CONNECTED:
		return false
	if a == null or not is_instance_valid(a.root) or a.root.get_parent() != client.scene_parent:
		return false
	if native_scene.is_empty() or client.scene_parent.scene_file_path != native_scene:
		return false
	var pair: String = client.project.pair
	return client.project.mode == policy and pair == ProjectSettings.get_setting(Sync.PAIR, "") and a.root.get_meta(Sync.SCOPE, "") == pair \
		and client.project.scoped(ready) and client.project.session(ready, client.binding) \
		and ready.revision == a.root.get_meta(Sync.INVENTORY, {}).get("revision")


func admit(client, j: Dictionary) -> bool:
	ready.clear()
	var a = client.applier
	var inventory: Dictionary = a.root.get_meta(Sync.INVENTORY, {})
	local_days = ProjectSettings.get_setting(DAYS, null)
	var setting = j.get("retention_days", 7) if local_days == null else local_days
	if j.get("catalog126") != 1 or not _days(setting) or not _days(j.get("retention_days", 7)):
		return false
	if inventory.get("revision") != j.revision or not inventory.missing.is_empty() or not unique(a):
		return false
	var records: Dictionary = a.root.get_meta(Sync.RECORDS, {})
	for owner in records:
		var barrier = records[owner].get("barrier", "")
		if barrier != "" and (not Sync.decimal(barrier) or not Sync.newer(j.revision, barrier)):
			return false
	for owner in inventory.retained:
		if not Sync.deleted(a, int(owner)):
			return false
	# A copied scene carries metadata, never the original's file authority.
	# Save As or a moved project needs a fresh catalog.
	if not is_instance_valid(client.scene_parent):
		return false
	native_scene = client.scene_parent.scene_file_path
	if native_scene.is_empty():
		return false
	var files = a.root.get_meta(FILES, {})
	if not files is Dictionary:
		return false
	for row in files.values():
		if not row is Dictionary or row.get("native") != native_scene.sha256_text():
			return false
	days = int(setting)
	policy = client.project.mode
	ready = client.binding.merged({"t":"catalog126", "v":1, "action":"ready",
		"project":j.project, "branch":j.branch, "destination":destination, "revision":j.revision})
	if not current(client):
		ready.clear()
	return not ready.is_empty()


# Walk fixed components relative to user data. Refuse symlinks, including a
# dangling destination. All variable components below are locally derived.
func folder(pair: String, kind: String) -> DirAccess:
	var dir := DirAccess.open("user://")
	var scene_key := "" if kind == "Events" else native_scene
	var scope := (destination + "/" + pair + "/" + scene_key).sha256_text().left(32)
	for part in ("Blendity126/" + scope + "/" + kind).split("/"):
		if dir == null or dir.is_link(part):
			return null
		if not dir.dir_exists(part) and dir.make_dir(part) != OK:
			return null
		if dir.change_dir(part) != OK:
			return null
	return dir


static func _free(dir: DirAccess, file: String) -> bool:
	return not dir.is_link(file) and not dir.file_exists(file) and not dir.dir_exists(file)


static func _valid(dir: DirAccess, file: String, digest: String) -> bool:
	if dir.is_link(file) or not dir.file_exists(file) or digest.length() != 64:
		return false
	var path := dir.get_current_dir().path_join(file)
	var input := FileAccess.open(path, FileAccess.READ)
	if input == null or input.get_length() <= 0 or input.get_length() > LIMIT:
		return false
	input.close()
	return FileAccess.get_sha256(path) == digest


static func _kind(j: Dictionary) -> String:
	if j.t == "mesh":
		return TYPES[0]
	if not j.non_color:
		return TYPES[1]
	return TYPES[2] if j.revision126.component.ends_with("_Normal_Map") else TYPES[3]


func reset_pending() -> void:
	pending.clear()
	pending_bytes = 0


func flush_pending(client) -> void:
	var batch := pending.values()
	reset_pending()
	for item in batch:
		var r: Dictionary = item.frame.revision126
		var records: Dictionary = client.applier.root.get_meta(Sync.RECORDS, {})
		var latest: Dictionary = records.get(r.object, {}).get("streams", {}).get(r.component, {})
		if latest.get("revision") == r.revision and latest.get("op") == "final" and latest.get("asset") == r.asset:
			capture(client, item.frame, item.payload)


func capture(client, j: Dictionary, payload: PackedByteArray) -> void:
	var r: Dictionary = j.revision126
	if r.op != "final" or j.t not in ["mesh", "texture"] or payload.is_empty() or payload.size() > LIMIT:
		return
	if ready.is_empty():
		# A final can arrive after sync_end but before the membership receipt.
		# Keep only the latest candidate per lane in this connection.
		var lane: String = r.object + "/" + r.component
		if pending.has(lane):
			pending_bytes -= pending[lane].payload.size()
			pending.erase(lane)
		if pending.size() < 512 and pending_bytes + payload.size() <= 64 * 1024 * 1024:
			pending[lane] = {"frame":{"t":j.t, "non_color":j.get("non_color"), "meshSource":j.get("meshSource", ""), "revision126":r}, "payload":payload}
			pending_bytes += payload.size()
		return
	if not ready_owner(client, r.object):
		return
	var root: Node = client.applier.root
	var files: Dictionary = root.get_meta(FILES, {})
	var pair: String = client.project.pair
	var fits := _fits(files, payload.size())
	if not fits and is_same(ProjectSettings.get_setting(Sync.ARCHIVE, false), true):
		_reconcile_active(client, files)
		fits = _fits(files, payload.size())
	if not fits:
		client.status = "Godot recovery cache full. Live edits still apply. Check Recovery settings."
		return
	var kind := _kind(j)
	var asset: String = (pair + "/" + r.object + "/" + r.component + "/" + r.asset).sha256_text()
	var file: String = asset + "-" + r.revision + ".bin"
	var dir := folder(pair, kind)
	var recovery := folder(pair, "Recovery/" + kind)
	if dir == null or recovery == null or files.has(file) or not _free(dir, file) or not _free(recovery, file):
		return
	var temp := file + ".part"
	if not _free(dir, temp):
		return
	var hash := HashingContext.new()
	hash.start(HashingContext.HASH_SHA256)
	hash.update(payload)
	var digest := hash.finish().hex_encode()
	var output := FileAccess.open(dir.get_current_dir().path_join(temp), FileAccess.WRITE)
	if output == null:
		return
	output.store_buffer(payload)
	output.flush()
	output.close()
	if not _valid(dir, temp, digest) or not current(client) or not _free(dir, file) or dir.rename(temp, file) != OK:
		return
	files[file] = {"native":native_scene.sha256_text(), "owner":r.object, "component":r.component, "asset":r.asset, "kind":kind,
		"revision":r.revision, "source":j.get("meshSource", ""), "digest":digest, "size":payload.size(), "barrier":"", "since":0}
	if is_same(ProjectSettings.get_setting(Sync.ARCHIVE, false), true):
		_retire_previous(client, files, asset, file, dir, recovery)
	root.set_meta(FILES, files)


static func _fits(files: Dictionary, incoming: int) -> bool:
	# Recovery versions do not consume the active asset budget.
	var total := incoming
	var active_count := 0
	var stored := incoming
	for entry in files.values():
		if not entry is Dictionary or not entry.get("size") is int or entry["size"] < 1 or entry["size"] > LIMIT:
			return false
		stored += entry["size"]
		if entry.get("since") == 0:
			total += entry["size"]
			active_count += 1
	return active_count < 512 and total <= 256 * 1024 * 1024 and files.size() < 4096 and stored <= 1024 * 1024 * 1024


# Local archiving may be enabled only after many accepted revisions.
# Reconcile against a verified newer committed file even if the newest
# incoming revision could not yet be stored because the cache was full.
func _reconcile_active(client, files: Dictionary) -> void:
	var records: Dictionary = client.applier.root.get_meta(Sync.RECORDS, {})
	var newest := {}
	var multiple := {}
	var pair: String = client.project.pair
	for file in files:
		var row = files[file]
		if not row is Dictionary or row.get("since") != 0 or row.get("native") != native_scene.sha256_text():
			continue
		if not Sync.decimal(row.get("owner"), "9007199254740991") or not Sync.decimal(row.get("revision")) or row.get("kind") not in TYPES:
			continue
		if not row.get("asset") is String or not row.get("component") is String or not row.get("digest") is String:
			continue
		var record: Dictionary = records.get(row.owner, {})
		if not record.get("receipts", {}).has(row.revision) or not ready_owner(client, row.owner):
			continue
		var asset: String = (pair + "/" + row.owner + "/" + row.component + "/" + row.asset).sha256_text()
		if file != asset + "-" + row.revision + ".bin":
			continue
		if newest.has(asset):
			multiple[asset] = true
			if not Sync.newer(row.revision, files[newest[asset]].revision):
				continue
		newest[asset] = file
	for asset in multiple:
		var file: String = newest[asset]
		var kind: String = files[file].kind
		var active := folder(pair, kind)
		var recovery := folder(pair, "Recovery/" + kind)
		if active != null and recovery != null and _free(recovery, file) and _free(active, file + ".part"):
			_retire_previous(client, files, asset, file, active, recovery)


func _retire_previous(client, files: Dictionary, asset: String, file: String, active: DirAccess, recovery: DirAccess) -> void:
	var latest: Dictionary = files[file]
	if not _valid(active, file, latest.digest) or not unique(client.applier):
		return
	for key in files:
		var row = files[key]
		if not row is Dictionary:
			continue
		if row.get("since") != 0 or row.get("kind") != latest.kind or not Sync.decimal(row.get("revision")):
			continue
		if key != asset + "-" + row.revision + ".bin" or not Sync.newer(latest.revision, row.revision):
			continue
		if row.get("native") != latest.native or row.get("owner") != latest.owner or row.get("component") != latest.component or row.get("asset") != latest.asset:
			continue
		if not row.get("digest") is String or not _valid(active, key, row.digest) or not _free(recovery, key):
			continue
		if not _free(active, key + ".part") or not current(client):
			return
		if active.rename(key, recovery.get_current_dir().path_join(key)) == OK:
			row.replaced = latest.revision
			_begin_retention(recovery, key, row, latest.revision, int(Time.get_unix_time_from_system()))


func ready_owner(client, owner: String) -> bool:
	return current(client) and client.applier.root.get_meta(Sync.INVENTORY).objects.has(owner) \
		and Sync.owned(client.applier, int(owner)) and not Sync.deleted(client.applier, int(owner))


# A scene alone cannot backdate the recovery clock. Keep a native
# reservation for each observed retirement, independent of editable metadata.
static func _stamp(file: String, row: Dictionary) -> String:
	return ("retired/" + file + "/" + row.digest + "/" + row.barrier + "/" + str(row.since)).sha256_text()


static func _begin_retention(recovery: DirAccess, file: String, row: Dictionary, barrier: String, now: int) -> void:
	row.since = now
	row.barrier = barrier
	if recovery.make_dir(_stamp(file, row)) != OK:
		row.since = 0


func maintain(client, now: int) -> void:
	if now <= 0 or not current(client) or not unique(client.applier) or not is_same(ProjectSettings.get_setting(Sync.ARCHIVE, false), true):
		return
	var root: Node = client.applier.root
	var files: Dictionary = root.get_meta(FILES, {})
	_reconcile_active(client, files)
	var verified := {}
	for file in files.keys():
		var row = files[file]
		if not file is String or not row is Dictionary or row.get("native") != native_scene.sha256_text():
			continue
		if not Sync.decimal(row.get("owner"), "9007199254740991"):
			continue
		if row.get("kind") not in TYPES or not Sync.decimal(row.get("revision")) or not row.get("digest") is String:
			continue
		if not row.get("component") is String or not row.get("asset") is String or not row.get("since") is int:
			continue
		var pair: String = client.project.pair
		var asset: String = (pair + "/" + row.owner + "/" + row.component + "/" + row.asset).sha256_text()
		if file != asset + "-" + row.revision + ".bin":
			continue
		var record: Dictionary = root.get_meta(Sync.RECORDS, {}).get(row.owner, {})
		if root.get_meta(Sync.UNLINKED, {}).has(row.owner):
			continue
		var live: bool = root.get_meta(Sync.INVENTORY).objects.has(row.owner)
		if live == record.get("deleted", false):
			continue
		var barrier = record.get("barrier")
		if live and row.has("replaced"):
			# A superseded payload is never the active version on owner Undo.
			var stream: Dictionary = record.get("streams", {}).get(row.component, {})
			if stream.get("op") != "final" or stream.get("asset") != row.asset or not Sync.decimal(stream.get("revision")):
				continue
			if not Sync.decimal(row.replaced) or Sync.newer(row.replaced, stream.revision):
				continue
			var replacement: String = asset + "-" + stream.revision + ".bin"
			var newer = files.get(replacement)
			if not newer is Dictionary or newer.get("since") != 0 or not newer.get("digest") is String or newer.get("kind") != row.kind:
				continue
			if not verified.has(replacement):
				var dir := folder(pair, row.kind)
				verified[replacement] = dir != null and _valid(dir, replacement, newer.digest)
			if not verified[replacement]:
				continue
			barrier = row.replaced
			live = false
		if not Sync.decimal(barrier) or not Sync.newer(barrier, row.revision) or not Sync.newer(ready.revision, barrier):
			continue
		var active := folder(pair, row.kind)
		var recovery := folder(pair, "Recovery/" + row.kind)
		if active == null or recovery == null or not _free(active, file + ".part"):
			continue
		var original := recovery if live else active
		var destination_dir := active if live else recovery
		# The rename itself is the commit. After an interrupted scene save,
		# observe the verified destination and restart the retention clock.
		if _valid(original, file, row.digest) and _free(destination_dir, file) and current(client):
			if original.rename(file, destination_dir.get_current_dir().path_join(file)) != OK:
				continue
			row.since = 0
		if not _valid(destination_dir, file, row.digest) or not _free(original, file):
			continue
		if live:
			row.since = 0
			row.barrier = ""
		elif row.since <= 0 or row.get("barrier") != barrier:
			_begin_retention(recovery, file, row, barrier, now)
		elif now >= row.since and now - row.since >= days * 86400 and current(client) \
				and recovery.dir_exists(_stamp(file, row)) and not recovery.is_link(_stamp(file, row)) \
				and is_same(ProjectSettings.get_setting(EXPIRE, false), true) \
				and is_same(ProjectSettings.get_setting(DAYS, null), local_days) and destination_dir.remove(file) == OK:
			files.erase(file)
	root.set_meta(FILES, files)


func reserve_event(pair: String) -> String:
	var dir := folder(pair, "Events")
	if dir == null:
		return ""
	var last := 0
	for entry in dir.get_directories():
		if not Sync.decimal(entry, "9223372036854775806"):
			return ""
		last = maxi(last, int(entry))
	var event := str(last + 1)
	return event if dir.make_dir(event) == OK else ""


# The sender assigns a fresh revision for replay. Never rewind the journal or
# install bytes directly into the scene outside ProjectSync.apply.
func verified_mesh(client, owner: String, revision: String) -> PackedByteArray:
	var empty := PackedByteArray()
	if not Sync.decimal(owner, "9007199254740991") or not Sync.decimal(revision):
		return empty
	if not ready_owner(client, owner) or not unique(client.applier):
		return empty
	var root: Node = client.applier.root
	var node := client.applier.objects[int(owner)] as MeshInstance3D
	if node == null or node.mesh == null or node.mesh != client.applier.managed_meshes.get(int(owner)):
		return empty
	if root.get_meta(Sync.UNLINKED, {}).has(owner) or node.get_meta("blendity_override", false):
		return empty
	if node.get_meta("blendity_instance127", "follow") != "follow":
		return empty
	var record: Dictionary = root.get_meta(Sync.RECORDS, {}).get(owner, {})
	var stream: Dictionary = record.get("streams", {}).get("mesh", {})
	if stream.get("op") != "final" or not record.get("receipts", {}).has(revision):
		return empty
	if not Sync.decimal(stream.get("revision")) or not Sync.newer(stream.revision, revision):
		return empty
	if not Sync.newer(revision, record.get("barrier", "")):
		return empty
	var pair: String = client.project.pair
	var file := (pair + "/" + owner + "/mesh/").sha256_text() + "-" + revision + ".bin"
	var row = root.get_meta(FILES, {}).get(file)
	if not row is Dictionary or row.get("native") != native_scene.sha256_text():
		return empty
	if row.get("kind") != "Meshes" or row.get("owner") != owner or row.get("revision") != revision:
		return empty
	if row.get("component") != "mesh" or row.get("asset") != "" or not row.get("digest") is String:
		return empty
	var source = row.get("source", "")
	if not source is String or (not source.is_empty() and not Sync.token(source)):
		return empty
	var expected := "" if source == "" else "%s/%s/0" % [pair, source]
	if node.get_meta("blendity_source127", "") != expected or node.mesh.get_meta("blendity_source127", "") != expected:
		return empty
	if not row.get("size") is int or row["size"] <= 0 or row["size"] > LIMIT:
		return empty
	var dir := folder(pair, "Recovery/Meshes" if row.has("replaced") else "Meshes")
	if dir == null or dir.is_link(file):
		return empty
	var input := FileAccess.open(dir.get_current_dir().path_join(file), FileAccess.READ)
	if input == null or input.get_length() != row["size"]:
		return empty
	var payload := input.get_buffer(row["size"])
	input.close()
	var hash := HashingContext.new()
	hash.start(HashingContext.HASH_SHA256)
	hash.update(payload)
	if payload.size() != row["size"] or hash.finish().hex_encode() != row.digest:
		return empty
	return payload if ready_owner(client, owner) else empty
