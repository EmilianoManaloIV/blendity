# SPDX-License-Identifier: GPL-2.0-or-later
# Scratch project only. godot --headless --path <copy> --script res://project_catalog_test.gd
# Writes are confined to a unique fixture scope in user://.
extends "res://scene126_test.gd"

const Sync := preload("res://addons/blendity_livelink/project_sync.gd")
const Catalog := preload("res://addons/blendity_livelink/project_catalog.gd")
const PAINT := {"t":"material", "key":31, "material126":"paint", "name":"Paint",
	"maps":{"Base Map":{"texture":51, "non_color":false}}}
const EDITED := "artist bytes"
const DAY := 86400

var project_token := ""
var scope := {}
var pair := ""
var destination := ""
var scene_paths: Array[String] = []
var fixture_undo: FixtureUndo


# Real receive() and native filesystem code with a captured outbound transport.
class FixtureClient extends "res://addons/blendity_livelink/link_client.gd":
	var online := true
	var sent: Array[Dictionary] = []

	func connected() -> bool:
		return online

	func _catalog_send(message: Dictionary) -> bool:
		sent.append(message.duplicate(true))
		return true


# Adapt the editor manager's context argument to native headless UndoRedo.
class FixtureUndo extends RefCounted:
	var history := UndoRedo.new()
	var removed: WeakRef

	func create_action(label: String, merge: int, _context: Object) -> void:
		history.create_action(label, merge)

	func add_do_method(node: Object, method: String, argument) -> void:
		history.add_do_method(Callable(node, method).bind(argument))

	func add_undo_method(node: Object, method: String, first, second = null) -> void:
		var callable := Callable(node, method)
		history.add_undo_method(callable.bind(first) if second == null else callable.bind(first, second))

	func add_undo_reference(node: Object) -> void:
		removed = weakref(node)
		history.add_undo_reference(node)

	func commit_action() -> void:
		history.commit_action()


func set_scope(case_name: String) -> void:
	scope = {"project":project_token, "branch":case_name, "scene":SCENE}
	pair = project_token + "/" + case_name + "/" + SCENE
	ProjectSettings.set_setting(Sync.PAIR, pair)


func header(client: Client, kind: String, session: String) -> Dictionary:
	return {"t":kind, "peer":client.peer_id, "session":session}


func fixture_client(holder: Node3D, mode: String, session: String) -> FixtureClient:
	var client := FixtureClient.new()
	client.change_scene(holder)
	client.applier = Applier.new(holder, holder)
	client.catalog.destination = destination
	client._hello()
	check(send(client, header(client, "ll125", session).merged({"v":1, "ready":true, "scene":SCENE}))
		and send(client, header(client, "sync126", session).merged(scope).merged({"mode":mode})),
		"bind the saved pair to the current session")
	return client


func snapshot(client: Client) -> bool:
	return check(send(client, {"t":"sync", "scene":"Catalog fixture", "objects":1})
		and send(client, PAINT) and send(client, {"t":"material", "key":32, "name":"Trim"})
		and send(client, OBJECT) and mesh(client, [0, 1], "initial")
		and send(client, {"t":"sync_end"}) and owned_node(client) != null,
		"commit a disposable native snapshot")


func inventory(client: Client, session: String, revision: String, owners: Array) -> Dictionary:
	return header(client, "inventory126", session).merged(scope).merged({
		"mode":client.project.mode, "revision":revision, "objects":owners, "catalog126":1, "retention_days":7})


func revision(client: Client, session: String, kind: String, component: String, op: String, number: String) -> Dictionary:
	return header(client, kind, session).merged({
		"revision126":scope.merged({"type":"revision126", "object":str(ID), "asset":"",
			"revision":number, "component":component, "op":op})})


func final_mesh(client: Client, session: String, number: String, op := "final") -> void:
	var message := revision(client, session, "mesh", "mesh", op, number)
	message.merge({"id":ID, "topology":"a", "verts":6})
	send(client, message, glb([1, 0]))


func final_texture(client: Client, session: String, number: String) -> void:
	var message := revision(client, session, "texture", "map_5_paint_Base_Map", "final", number)
	message.merge({"key":51, "format":"png", "name":"Fixture paint", "width":4, "height":4, "non_color":false})
	message.revision126.asset = "material_paint"
	var image := Image.create(4, 4, false, Image.FORMAT_RGBA8)
	image.fill(Color.CHARTREUSE)
	send(client, message, image.save_png_to_buffer())


func control(client: Client, session: String, delete: bool, number: String) -> bool:
	var message := revision(client, session, "delete" if delete else "restore126", "root",
		"delete" if delete else "restore", number)
	return send(client, message.merged({"id":ID, "mode":client.project.mode}))


func rows(client: Client) -> Dictionary:
	return client.applier.root.get_meta(Catalog.FILES, {})


func file_for(client: Client, kind: String, number: String) -> String:
	for file in rows(client):
		var row: Dictionary = rows(client)[file]
		if row.kind == kind and row.revision == number:
			return file
	return ""


func catalog_reopen(holder: Node3D, label := "", preserve_original := false) -> Node3D:
	var scene := PackedScene.new()
	var path := holder.scene_file_path
	if not label.is_empty():
		path = "user://" + project_token + "-" + label + ".tscn"
	if not check(not path.is_empty() and scene.pack(holder) == OK and ResourceSaver.save(scene, path) == OK,
			"save native scene checkpoint"):
		return null
	if not scene_paths.has(path):
		scene_paths.append(path)
	if not preserve_original:
		holder.free()
	var loaded := ResourceLoader.load(path, "PackedScene", ResourceLoader.CACHE_MODE_REPLACE) as PackedScene
	if not check(loaded != null, "reopen native scene from disk"):
		return null
	var copy := loaded.instantiate() as Node3D
	check(copy.scene_file_path == path, "loaded scene retains its native saved path")
	root.add_child(copy)
	return copy


func lifecycle(holder: Node3D) -> void:
	set_scope("lifecycle")
	var client := fixture_client(holder, "automatic", "first")
	if not snapshot(client):
		return
	var complete := inventory(client, "first", "100", [str(ID)])
	send(client, complete.merged({"session":"wrong"}, true))
	send(client, complete.merged({"objects":[str(ID), "42"]}, true))
	check(client.sent.is_empty(), "foreign and uncommitted native inventory never request ready")
	complete.revision = "101"
	send(client, complete)
	check(client.sent.size() == 1 and client.sent[0] == {
		"t":"catalog126", "v":1, "peer":client.peer_id, "session":"first", "project":scope.project,
		"branch":scope.branch, "scene":SCENE, "destination":destination, "revision":"101", "action":"ready"},
		"complete matching native inventory sends exact ready frame")
	check(client.catalog.days == 7, "project retention defaults to seven days")

	ProjectSettings.set_setting(Sync.ARCHIVE, false)
	final_mesh(client, "first", "108", "preview")
	check(rows(client).is_empty(), "preview does not create generated files")
	final_mesh(client, "first", "108")
	final_mesh(client, "first", "108")
	final_mesh(client, "first", "109")
	final_texture(client, "first", "110")
	check(rows(client).size() == 3, "accepted final meshes and color texture are cataloged once")
	var moved_file := file_for(client, "Meshes", "108")
	var edited_file := file_for(client, "Meshes", "109")
	var texture_file := file_for(client, "Textures/Color", "110")
	if not check(not moved_file.is_empty() and not edited_file.is_empty() and not texture_file.is_empty()
			and moved_file.get_slice("-", 0) == edited_file.get_slice("-", 0), "mesh revisions retain one typed stable ID"):
		return
	var active: DirAccess = client.catalog.folder(pair, "Meshes")
	var recovered: DirAccess = client.catalog.folder(pair, "Recovery/Meshes")
	var color: DirAccess = client.catalog.folder(pair, "Textures/Color")
	var color_recovery: DirAccess = client.catalog.folder(pair, "Recovery/Textures/Color")
	if not check(active != null and recovered != null and color != null and color_recovery != null
			and active.file_exists(moved_file) and color.file_exists(texture_file), "native typed files are present"):
		return

	send(client, inventory(client, "first", "120", []))
	check(client.sent.size() == 1 and active.file_exists(moved_file), "absence without explicit retirement preserves bytes")
	var edited_path := active.get_current_dir().path_join(edited_file)
	var updater := FileAccess.open(edited_path, FileAccess.WRITE)
	if not check(updater != null, "fixture can edit one generated file"):
		return
	updater.store_string(EDITED)
	updater.close()
	ProjectSettings.set_setting(Sync.ARCHIVE, true)
	control(client, "first", true, "130")
	control(client, "first", false, "129")
	final_mesh(client, "first", "131")
	check(Sync.deleted(client.applier, ID) and rows(client).size() == 3, "root retirement fences stale Undo and late finals")
	send(client, inventory(client, "first", "128", []))
	check(active.file_exists(moved_file) and not recovered.file_exists(moved_file), "inventory older than retirement cannot move bytes")

	# Interrupt after a native rename but before the scene checkpoint records it.
	var moved_path := recovered.get_current_dir().path_join(moved_file)
	var digest := FileAccess.get_sha256(active.get_current_dir().path_join(moved_file))
	if not check(active.rename(moved_file, moved_path) == OK, "fixture interrupts after verified Recovery rename"):
		return
	holder = catalog_reopen(holder)
	if holder == null:
		return
	client = fixture_client(holder, "automatic", "second")
	control(client, "second", false, "129")
	check(Sync.deleted(client.applier, ID) and rows(client).has(moved_file), "native checkpoint preserves stable ID and root barrier")
	if not snapshot(client):
		holder.free()
		return
	ProjectSettings.set_setting(Catalog.DAYS, 2)
	send(client, inventory(client, "second", "140", []))
	check(not active.file_exists(moved_file) and FileAccess.get_sha256(moved_path) == digest
		and rows(client)[moved_file].since > 0, "reopen reconciles interrupted rename and restarts retention")
	check(FileAccess.get_file_as_string(edited_path) == EDITED and not recovered.file_exists(edited_file),
		"explicit retirement preserves edited bytes")
	check(not color.file_exists(texture_file) and color_recovery.file_exists(texture_file),
		"unused private color asset moves to typed Recovery")
	var recovered_at: int = rows(client)[moved_file].since
	client.catalog.maintain(client, recovered_at + 3 * DAY)
	check(recovered.file_exists(moved_file), "elapsed retention without local authorization preserves Recovery")
	ProjectSettings.set_setting(Catalog.EXPIRE, true)
	client.online = false
	client.catalog.maintain(client, recovered_at + 3 * DAY)
	check(recovered.file_exists(moved_file), "disconnected maintenance cannot expire Recovery")
	client.online = true
	ProjectSettings.set_setting(Catalog.DAYS, 3)
	client.catalog.maintain(client, recovered_at + 3 * DAY)
	check(recovered.file_exists(moved_file), "changed retention setting requires a fresh inventory")
	ProjectSettings.set_setting(Catalog.DAYS, 2)
	client.catalog.maintain(client, recovered_at + DAY)
	check(recovered.file_exists(moved_file), "authorization respects the current configured retention days")

	ProjectSettings.set_setting(Catalog.EXPIRE, false)
	control(client, "second", false, "150")
	send(client, inventory(client, "second", "160", [str(ID)]))
	check(active.file_exists(moved_file) and not recovered.file_exists(moved_file)
		and FileAccess.get_sha256(active.get_current_dir().path_join(moved_file)) == digest
		and not Sync.deleted(client.applier, ID), "newer source Undo restores exact bytes and owner")
	control(client, "second", true, "170")
	send(client, inventory(client, "second", "180", []))
	recovered_at = rows(client)[moved_file].since
	ProjectSettings.set_setting(Catalog.EXPIRE, true)
	ProjectSettings.set_setting(Sync.PAIR, project_token + "/switched/" + SCENE)
	client.catalog.maintain(client, recovered_at + 3 * DAY)
	check(recovered.file_exists(moved_file), "changed local scope cannot authorize expiry")
	ProjectSettings.set_setting(Sync.PAIR, pair)
	send(client, inventory(client, "second", "181", []))
	client.catalog.maintain(client, recovered_at + 3 * DAY)
	check(not recovered.file_exists(moved_file) and not rows(client).has(moved_file)
		and FileAccess.get_file_as_string(edited_path) == EDITED,
		"current authorized expiry removes only verified Recovery bytes")
	holder.free()


func local_decisions(holder: Node3D) -> void:
	set_scope("decisions")
	var client := fixture_client(holder, "two_way", "first")
	if not snapshot(client):
		return
	var wall := owned_node(client)
	fixture_undo = FixtureUndo.new()
	client.undo_manager = fixture_undo
	send(client, inventory(client, "first", "100", [str(ID)]))
	var copy := wall.duplicate() as MeshInstance3D
	client.applier.root.add_child(copy)
	check(not client.remove_selected(wall) and wall.get_parent() == client.applier.root,
		"ambiguous duplicate owner cannot originate a removal")
	copy.free()
	if not check(client.remove_selected(wall) and client.sent.size() == 1
			and wall.get_parent() == null, "undoable explicit local removal sends no reverse frame"):
		return
	var current := client.removal.duplicate()
	client.confirm_reverse(current.merged({"event":"999"}, true))
	check(client.sent.size() == 1, "stale confirmation cannot request reverse deletion")
	client.confirm_reverse(current)
	client.confirm_reverse(current)
	check(client.sent.size() == 2 and client.sent[1].action == "reverse"
		and client.sent[1].event == current.event and client.sent[1].owner == str(ID)
		and client.sent[1].revision == "100", "separate confirmation sends one exact current reverse request")
	check(fixture_undo.history.undo() and wall.get_parent() == client.applier.root, "undo restores the native object")
	client.keep_source()
	check(client.sent.size() == 3 and client.sent[2].action == "cancel"
		and client.sent[2].event == current.event, "undo and keep source revoke the exact outstanding event")
	check(client.remove_selected(wall) and Sync.newer(client.removal.event, current.event),
		"another explicit removal reserves a distinct increasing event")
	var newest_event: String = client.removal.event
	client.keep_source()
	check(Sync.resolve_local(client.applier, [str(ID)], true) and client.sent.size() == 3,
		"explicit local Unlink preserves the source")
	holder = catalog_reopen(holder)
	if holder == null:
		return
	var unlinked := fixture_client(holder, "protect", "second")
	send(unlinked, {"t":"sync", "scene":"Unlinked", "objects":1})
	send(unlinked, OBJECT)
	check(send(unlinked, {"t":"sync_end"}) and owned_node(unlinked) == null
		and unlinked.sent.is_empty(), "reconnect preserves Unlink without reverse traffic")
	check(Sync.newer(unlinked.catalog.reserve_event(pair), newest_event),
		"local event IDs are never reused after native reopen")
	holder.free()


func shared_asset(holder: Node3D) -> void:
	set_scope("shared")
	var client := fixture_client(holder, "protect", "first")
	if not snapshot(client):
		return
	check(send(client, OBJECT.merged({"id":42, "name":"Shared paint user"}, true)),
		"commit a second native owner with the same material binding")
	send(client, inventory(client, "first", "100", [str(ID), "42"]))
	check(client.sent.size() == 1 and owned_node(client) != null,
		"the complete paired inventory contains both native owners")
	final_texture(client, "first", "101")
	check(rows(client).is_empty(), "a shared native material's texture is excluded from private Recovery")


func reverse_result(holder: Node3D) -> void:
	set_scope("reverse_result")
	var client := fixture_client(holder, "two_way", "first")
	if not snapshot(client):
		return
	fixture_undo = FixtureUndo.new()
	client.undo_manager = fixture_undo
	var wall := owned_node(client)
	send(client, inventory(client, "first", "100", [str(ID)]))
	if not check(client.remove_selected(wall), "stage reverse test through explicit native removal"):
		return
	client.confirm_reverse(client.removal.duplicate())
	if not check(client.sent.size() == 2 and client.sent[1].action == "reverse",
			"send the separately confirmed request before the source response"):
		return
	check(control(client, "first", true, "110") and Sync.deleted(client.applier, ID)
		and client.removal.is_empty() and not client.applier.objects.has(ID)
		and client.sent.size() == 2, "JSON source delete retires the detached owner without a spurious cancel")
	check(send(client, {"t":"sync", "scene":"After source confirmation", "objects":0})
		and send(client, {"t":"sync_end"}) and is_instance_valid(wall) and wall.get_parent() == null,
		"fresh native snapshot commits without freeing the Undo-held node")
	send(client, inventory(client, "first", "120", []))
	check(client.sent.size() == 3 and client.sent[2].action == "ready"
		and client.sent[2].revision == "120", "reverse response settles into fresh complete ready")


func copied_scene(holder: Node3D) -> void:
	set_scope("copy")
	var client := fixture_client(holder, "protect", "first")
	if not snapshot(client):
		return
	send(client, inventory(client, "first", "100", [str(ID)]))
	final_mesh(client, "first", "101")
	var file := file_for(client, "Meshes", "101")
	var active: DirAccess = client.catalog.folder(pair, "Meshes")
	if not check(not file.is_empty() and active != null and active.file_exists(file), "original scene owns generated bytes"):
		return
	var copied := catalog_reopen(holder, "copied-metadata", true)
	if copied == null:
		return
	var clone := fixture_client(copied, "protect", "second")
	if snapshot(clone):
		send(clone, inventory(clone, "second", "110", [str(ID)]))
		check(copied.scene_file_path != holder.scene_file_path and rows(clone).has(file)
			and clone.sent.is_empty() and not clone.catalog.current(clone) and active.file_exists(file),
			"saved scene copy carries metadata without acquiring the original file authority")
	copied.free()


func early_and_superseding(holder: Node3D) -> void:
	set_scope("superseding")
	ProjectSettings.set_setting(Catalog.EXPIRE, false)
	ProjectSettings.set_setting(Sync.ARCHIVE, true)
	var client := fixture_client(holder, "automatic", "first")
	if not snapshot(client):
		return
	final_mesh(client, "first", "101")
	check(rows(client).is_empty(), "early final creates no private file before ready")
	send(client, inventory(client, "first", "102", [str(ID)]))
	check(client.sent.size() == 1 and not file_for(client, "Meshes", "101").is_empty(),
		"complete ready catalogs the retained early final")

	var message := revision(client, "first", "mesh", "mesh", "final", "103")
	message.merge({"id":ID, "topology":"superseded", "verts":6})
	var payloads := [glb([0, 1]), glb([1, 0])]
	for number in range(103, 623):
		message.revision126.revision = str(number)
		if not send(client, message, payloads[number % payloads.size()]):
			check(false, "receiver remains available after repeated generated finals")
			return
	check(not file_for(client, "Meshes", "622").is_empty(),
		"more than 512 superseding finals still catalog the newest mesh")
	final_texture(client, "first", "623")
	check(not file_for(client, "Textures/Color", "623").is_empty(),
		"one superseding stream cannot starve an unrelated valid texture")


func archive_after_full_cache(holder: Node3D) -> void:
	set_scope("archive_after_full_cache")
	ProjectSettings.set_setting(Sync.ARCHIVE, false)
	ProjectSettings.set_setting(Catalog.EXPIRE, false)
	var client := fixture_client(holder, "automatic", "first")
	if not snapshot(client):
		return
	send(client, inventory(client, "first", "100", [str(ID)]))
	var message := revision(client, "first", "mesh", "mesh", "final", "101")
	message.merge({"id":ID, "topology":"archive disabled", "verts":6})
	var payload := glb([0, 1])
	for number in range(101, 613):
		message.revision126.revision = str(number)
		if not send(client, message, payload):
			check(false, "receiver accepts native finals with archival disabled")
			return
	var old_file := file_for(client, "Meshes", "101")
	var latest_file := file_for(client, "Meshes", "612")
	var active: DirAccess = client.catalog.folder(pair, "Meshes")
	var recovery: DirAccess = client.catalog.folder(pair, "Recovery/Meshes")
	if not check(rows(client).size() == 512 and active != null and recovery != null
			and active.file_exists(old_file) and active.file_exists(latest_file)
			and not recovery.file_exists(old_file), "archival disabled leaves 512 accepted finals active"):
		return

	ProjectSettings.set_setting(Sync.ARCHIVE, true)
	send(client, inventory(client, "first", "700", [str(ID)]))
	check(client.sent.size() == 2 and client.sent[1].revision == "700"
		and recovery.file_exists(old_file) and not active.file_exists(old_file) and active.file_exists(latest_file),
		"fresh matching inventory recovers superseded versions after archival is enabled")
	final_mesh(client, "first", "701")
	final_texture(client, "first", "702")
	check(not file_for(client, "Meshes", "701").is_empty() and not file_for(client, "Textures/Color", "702").is_empty(),
		"reconciled active capacity admits the next mesh and unrelated texture")


func legacy(holder: Node3D) -> void:
	ProjectSettings.set_setting(Sync.PAIR, "")
	var client := attach(holder)
	client._hello()
	if not snapshot(client):
		return
	var wall := owned_node(client)
	var before := wall.mesh
	send(client, {"t":"inventory126", "catalog126":1, "objects":[str(ID)]})
	check(mesh(client, [1], "legacy") and wall.mesh != before and rows(client).is_empty(),
		"unpaired legacy sync still updates geometry without cataloging files")


func release_fixture_undo() -> void:
	if fixture_undo == null:
		return
	# UndoRedo is a manual-lifetime Object. It owns the detached wall until
	# the action is undone or the history is destroyed.
	var history := fixture_undo.history
	var removed := fixture_undo.removed
	var wall: Node = removed.get_ref() if removed != null else null
	var detached := is_instance_valid(wall) and wall.get_parent() == null
	history.free()
	fixture_undo = null
	check(not is_instance_valid(history), "catalog fixture releases its native Undo history")
	check(detached and removed.get_ref() == null, "discarding the applied removal releases its detached wall")


func run() -> void:
	project_token = "fixture1317_" + Crypto.new().generate_random_bytes(12).hex_encode()
	destination = "godot_" + project_token
	var saved := {}
	for key in [Sync.PAIR, Sync.ARCHIVE, Sync.AUTO, Catalog.DAYS, Catalog.EXPIRE]:
		saved[key] = ProjectSettings.get_setting(key, null)
	ProjectSettings.set_setting(Sync.ARCHIVE, true)
	ProjectSettings.set_setting(Sync.AUTO, false)
	ProjectSettings.set_setting(Catalog.EXPIRE, false)
	ProjectSettings.set_setting(Catalog.DAYS, null)
	for test in [Callable(self, "lifecycle"), Callable(self, "local_decisions"), Callable(self, "shared_asset"),
			Callable(self, "reverse_result"), Callable(self, "copied_scene"),
			Callable(self, "early_and_superseding"), Callable(self, "archive_after_full_cache"), Callable(self, "legacy")]:
		var fresh := Node3D.new()
		root.add_child(fresh)
		var holder := catalog_reopen(fresh, String(test.get_method()))
		if not is_instance_valid(holder):
			if is_instance_valid(fresh):
				fresh.free()
			continue
		test.call(holder)
		release_fixture_undo()
		if is_instance_valid(holder):
			holder.free()
	for path in scene_paths:
		DirAccess.remove_absolute(path)
	for key in saved:
		ProjectSettings.set_setting(key, saved[key])
	print("1317 ", checks, " checks, ", failures, " failures")
	quit(int(failures > 0 or checks < 40))
