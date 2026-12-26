# SPDX-License-Identifier: GPL-2.0-or-later
# The connection: a StreamPeerTCP polled from the plugin's _process, at most 20 ms of applying a frame so the editor
# stays responsive; what isn't read stays in the socket, where Blendity replaces stale updates with newer ones.
# With Auto Connect on it reads Blendity's discovery file every 2 seconds while not connected, and after Blendity
# closes or restarts waits for it again; Disconnect holds it off until Connect.
extends RefCounted

const ProjectSync := preload("project_sync.gd")
var project := ProjectSync.new()
const Catalog := preload("project_catalog.gd")
var catalog := Catalog.new()
var removal := {}
var missing_owners := []
var check_presence := false

const Stream := preload("link_stream.gd")
const Applier := preload("link_applier.gd")
const Discovery := preload("link_discovery.gd")

const BUDGET_MS := 20.0
const WATCH_SECONDS := 2.0
const CONNECT_SECONDS := 0.5

const Bulk := preload("link_bulk.gd")
var bulk := Bulk.new()
var undo_manager: Object

const MODULES := ["materials", "lighting", "bake", "render_profile", "capture", "return_edits"]
var profile_status := ""
var peer_id := ""
var binding := {}
var _sessions := {}
var _handlers := {}
var _modules := []
var _receipts := PackedByteArray()
var _stage = null
var _holder: Node
var _expected := 0
var _synced := false
var _switching := false
var _reconnect := false
var _stage_bytes := 0
var peer: StreamPeerTCP = null
var stream = Stream.new()
var applier = null
var status := "Not connected"
var messages := 0
var auto_connect := true
var manual_port := 0   # 0: the discovery file's port
var held := false      # Disconnect pressed
var scene_parent: Node = null   # where the "Blendity Live Link" node goes
var scene_owner: Node = null
var _next_watch := 0.0
var _pending_since := -1.0
var _pending_scene := ""


func connected() -> bool:
	return peer != null and _pending_since < 0.0


func _now() -> float:
	return Time.get_ticks_msec() / 1000.0


## Starts connecting to `port`; the next polls finish it (a connection is never waited for on the editor's frame).
func connect_to(port: int, scene := "") -> bool:
	disconnect_link(status)
	if port < 1 or port > 65535:
		status = "The port must be 1 to 65535."
		return false
	var p := StreamPeerTCP.new()
	if p.connect_to_host("127.0.0.1", port) != OK:
		status = "Couldn't connect to 127.0.0.1:%d. Start Live Link in Blendity first." % port
		return false
	peer = p
	_pending_since = _now()
	_pending_scene = scene
	status = "Connecting to 127.0.0.1:%d..." % port
	return true


func disconnect_link(why := "Not connected") -> void:
	if peer != null:
		peer.disconnect_from_host()
	peer = null
	project.display.reset()
	catalog = Catalog.new()
	removal.clear()
	project = ProjectSync.new()
	_cancel_stage()
	bulk.reset()
	bulk = Bulk.new()
	_reset_features()
	_sessions.clear()
	_receipts.clear()
	_handlers.clear()
	_modules.clear()
	_synced = false
	peer_id = ""
	profile_status = ""
	stream = Stream.new()
	if applier != null:
		applier.volumes.pending.clear()
		applier.volumes.latest.clear()
	_pending_since = -1.0
	status = why


func change_scene(scene: Node) -> void:
	disconnect_link("Another scene is open: connecting it")
	_switching = false
	_reconnect = false
	missing_owners.clear()
	check_presence = false
	applier = null
	scene_parent = scene
	scene_owner = scene


func hold() -> void:
	disconnect_link("Disconnected (Connect to follow Blendity again)")
	held = true


## One look at the discovery file (or the typed port).
func try_auto_connect() -> bool:
	if peer != null:
		return true
	var found := Discovery.read()
	var port := manual_port if manual_port > 0 else int(found.get("port", 0))
	if port == 0:
		status = "Waiting for Blendity... (start it, or Window > Live Link > Start)"
		return false
	return connect_to(port, str(found.get("scene", "")))


func _finish_connect() -> void:
	peer.poll()
	var st := peer.get_status()
	if st == StreamPeerTCP.STATUS_CONNECTED:
		_pending_since = -1.0
		peer.set_no_delay(true)
		if not _can_adopt():
			hold()
			status = "Rename the unrelated Blendity Live Link node before connecting."
			return
		var hello := _hello()
		if hello.is_empty():
			hold()
			status = "Check the Blendity project pairing and saved destination scope."
			return
		if peer.put_data(hello) != OK:
			disconnect_link("Live Link handshake failed")
			return
		stream = Stream.new()
		applier = Applier.new(scene_parent, scene_owner)
		messages = 0
		held = false
		status = "Connected to Blendity (%s)" % _pending_scene if not _pending_scene.is_empty() else "Connected to 127.0.0.1:%d" % peer.get_connected_port()
		return
	if st == StreamPeerTCP.STATUS_CONNECTING and _now() - _pending_since < CONNECT_SECONDS:
		return
	disconnect_link("Waiting for Blendity... (port %d not answering)" % peer.get_connected_port() if auto_connect else "Couldn't connect. Start Live Link in Blendity first.")


## Once a frame: the watch while not connected, a pending connection, then messages for at most 20 ms.
func poll() -> void:
	if not is_instance_valid(scene_parent):
		if peer != null:
			disconnect_link("Open a scene to connect")
		return
	if peer == null:
		if auto_connect and not held and _now() >= _next_watch and scene_parent != null:
			_next_watch = _now() + WATCH_SECONDS
			try_auto_connect()
		return
	if _pending_since >= 0.0:
		_finish_connect()
		return
	if not is_instance_valid(applier.root) or applier.root.get_parent() != scene_parent:
		hold()
		return
	if not removal.is_empty() and not _pending_current():
		_cancel_removal()
		if peer == null:
			return
		check_presence = true
	if check_presence and removal.is_empty() and _synced and not project.pair.is_empty():
		check_presence = false
		if _pause_missing():
			return
	if bulk.invalidated:
		hold()
		status = "Bulk change undone. Connect again for a fresh snapshot."
		return
	if bulk.worker != null:
		peer.poll()
		if peer.get_status() != StreamPeerTCP.STATUS_CONNECTED:
			disconnect_link("Disconnected during transfer")
			return
		var receipt := bulk.finish(applier)
		if receipt.is_empty():
			return
		if not receipt.applied:
			status = "Rejected %s revision %s. Check the source mesh, placement and local overrides." % [receipt.feature, receipt.revision]
		elif receipt.feature == "atlas":
			status = "Atlas preview updated (%d objects). Native lighting is unchanged." % bulk.atlas.owners.size()
		if not _receipt(receipt, receipt.feature, receipt.applied):
			disconnect_link("Bulk receipt write failed")
			return
	if not _flush_receipts():
		disconnect_link("Live Link receipt write failed")
		return
	if _receipts.is_empty():
		_drain()
	if connected() and _synced and _stage == null:
		applier.flush()


func _drain() -> void:
	var start := Time.get_ticks_usec()
	var remaining := 128
	while remaining > 0 and (Time.get_ticks_usec() - start) / 1000.0 < BUDGET_MS:
		var m = stream.next_message()
		if m != null:
			remaining -= 1
			if not receive(m[0], m[1]):
				if _reconnect and peer.get_connected_port() > 0:
					_reconnect = false
					connect_to(peer.get_connected_port())
				else:
					disconnect_link("Invalid Live Link snapshot. Waiting for a fresh sync.")
				return
			if peer == null:
				return
			messages += 1
			if bulk.worker != null:
				return
			continue
		if not stream.error.is_empty():
			disconnect_link(stream.error)
			return
		if not _read():
			return


## More bytes into the stream: false when none are waiting (or Blendity closed the connection).
func _read() -> bool:
	peer.poll()
	if peer.get_status() != StreamPeerTCP.STATUS_CONNECTED:
		disconnect_link("Blendity closed the connection - waiting for it again" if auto_connect else "Blendity closed the connection")
		return false
	var n := peer.get_available_bytes()
	if n <= 0:
		return false
	var got := peer.get_partial_data(mini(n, 1 << 20))
	if got[0] != OK:
		disconnect_link("Blendity closed the connection")
		return false
	stream.feed(got[1])
	return true


func _can_adopt() -> bool:
	var old := scene_parent.get_node_or_null(Applier.ROOT_NAME)
	if old == null:
		return true
	if not old is Node3D:
		return false
	if old.has_meta("blendity_link"):
		return true
	for child in old.get_children():
		if child.has_meta("blendity_id") or (child is WorldEnvironment and child.name == Applier.WORLD_NAME):
			return true
	return false


static func _renderer() -> String:
	if RenderingServer.has_method("get_current_rendering_method"):
		return str(RenderingServer.call("get_current_rendering_method"))
	return "unknown"


func _hello() -> PackedByteArray:
	var app := "Godot %s" % Engine.get_version_info().get("string", "")
	peer_id = "godot-%d-%d" % [get_instance_id(), Time.get_ticks_usec()]
	var renderer := _renderer()
	if not project.configure():
		return PackedByteArray()
	if is_instance_valid(scene_parent):
		var root := scene_parent.get_node_or_null(Applier.ROOT_NAME)
		if root != null and root.get_meta(ProjectSync.SCOPE, project.pair) != project.pair:
			return PackedByteArray()
	if not project.pair.is_empty():
		# Reserve room for the local scope and AC2. Use standard material
		# records so descriptor overrides cannot mask newer map pixels.
		var offer: Dictionary = JSON.parse_string(Discovery.hello(app).get_string_from_utf8())
		offer.ll125 = "1|%s|ready|geometry126=1,texture126=1,recovery126=1,alpha126=1" % peer_id
		offer.pair126 = project.pair
		offer.png126 = true
		var paired := (JSON.stringify(offer) + "\n").to_utf8_buffer()
		profile_status = "Waiting for paired project"
		return paired if paired.size() <= 512 else PackedByteArray()
	var features := PackedStringArray()
	for module in MODULES:
		var handler = Applier.optional_module(module)
		if handler == null or not handler.has_method("ll125_features") or not handler.has_method("ll125_receive"):
			continue
		var supported: Dictionary = handler.ll125_features(renderer)
		if module == "return_edits" and is_instance_valid(scene_owner):
			supported = {"edits":1}
		for key in supported:
			if supported[key] == 1 and _token(key, 32) and not _handlers.has(key) and key != "transport":
				if not _modules.has(handler):
					_modules.append(handler)
				_handlers[key] = handler
				features.append(key + "=1")
	if _handlers.has("materials"):
		features.append_array(["transport=1", "assets=1", "atlas=1"])
		bulk.history = undo_manager
	if not features.is_empty():
		features.append("ack=1")
	var extension := "1|%s|ready|%s" % [peer_id, ",".join(features)]
	var line := Discovery.hello(app, extension)
	if line.size() > 512:
		_handlers.clear()
		_modules.clear()
		peer_id = ""
		profile_status = renderer + " · legacy (offer too long)"
		return Discovery.hello(app)
	profile_status = renderer + " · legacy until negotiated"
	return line


static func _token(value, limit: int, scene := false) -> bool:
	if not value is String or value.is_empty() or value.length() > limit:
		return false
	for c in value:
		if c in "_-" or (not scene and c in ".:"):
			continue
		if not (c >= "0" and c <= "9" or c >= "a" and c <= "z" or c >= "A" and c <= "Z"):
			return false
	return true


func _reset_features() -> void:
	for handler in _modules:
		if handler.has_method("ll125_reset"):
			handler.ll125_reset()
	if applier != null and applier.mesh_assets != null:
		applier.mesh_assets.ll125_reset()
	binding.clear()


func _announce(j: Dictionary) -> bool:
	if peer_id.is_empty() or j.get("peer") != peer_id or j.get("v") != 1 or not j.ready is bool:
		return true
	if not _token(j.get("scene"), 128, true) or not _token(j.get("session"), 64):
		return true
	if _sessions.has(j.session):
		return true
	if not _sessions.is_empty():
		# Ready peers get only deltas on a sender scene change. A new socket
		# requests the full snapshot, including unchanged IDs in the new scene.
		_switching = true
		_reconnect = true
		return false
	_sessions[j.session] = true
	var renderer := _renderer()
	if not j.ready or (_handlers.is_empty() and project.pair.is_empty()):
		profile_status = renderer + " · legacy only"
		return true
	binding = {"peer":peer_id, "scene":j.scene, "session":j.session}
	if _handlers.has("edits"):
		_handlers.edits.start_session(applier, binding.scene, peer_id)
	profile_status = renderer + " · " + ", ".join(PackedStringArray(_handlers.keys()))
	return true


func _cancel_stage() -> void:
	_stage = null
	if is_instance_valid(_holder):
		_holder.free()
	_holder = null


func _commit_stage() -> void:
	_stage.flush()
	if _synced:
		var revisions := bulk.latest.duplicate()
		bulk.reset()
		bulk.latest = revisions
	var incoming: String = _stage.root.get_meta("blendity_scene")
	var previous: String = str(applier.root.get_meta("blendity_scene", incoming))
	# The legacy scene field is a display name. A verified pairing survives
	# renames and can only adopt owners checked by project.prepare.
	var same_scene := not _switching and previous == incoming
	if not project.pair.is_empty():
		same_scene = applier.root.get_meta(ProjectSync.SCOPE, "") == project.pair
	applier.transfer_local(_stage, same_scene)
	_switching = false
	var old: Node = applier.root
	scene_parent.remove_child(old)
	old.queue_free()
	applier = _stage
	_holder.remove_child(applier.root)
	scene_parent.add_child(applier.root)
	applier.owner_node = scene_owner
	applier._own_tree(applier.root)
	_cancel_stage()
	_synced = true
	if edits_ready():
		_handlers.edits.start_session(applier, binding.scene, peer_id)


static func _integer(value, minimum: int, maximum: int) -> bool:
	return (value is float or value is int) and value >= minimum and value <= maximum and int(value) == value


## False means abandon the connection. Never replay the tail of a failed snapshot as deltas.
func receive(j: Dictionary, bin: PackedByteArray) -> bool:
	var t = j.get("t")
	if not project.pair.is_empty():
		if ProjectSettings.get_setting(ProjectSync.PAIR, "") != project.pair:
			return false
		if t == "ll125" and j.has("ready"):
			return _announce(j)
		if t == "sync126":
			if not bin.is_empty() or not project.start(j, binding, applier):
				return false
			if _pause_missing(true):
				return true
			profile_status = "Paired · " + project.mode
			return true
		# A late hello can follow an unsolicited legacy snapshot.
		if project.mode.is_empty():
			return true
		if j.has("revision126") or t in ["inventory126", "restore126", "delete"]:
			if _stage != null:
				_cancel_stage()
				return false
			if not project.session(j, binding):
				return true
			if t in ["delete", "restore126"]:
				# A durable replay may precede a snapshot of a saved pair.
				if not _synced and (applier.root.get_meta(ProjectSync.SCOPE, "") != project.pair or not Catalog.unique(applier)):
					return true
				if j.has("revision126") and project.apply(j, bin, applier):
					if not removal.is_empty() and removal.owner == str(int(j.id)) and t == "delete" and _pending_current():
						# Undo history owns the detached node. Never free it.
						applier.objects.erase(int(j.id))
						applier._remove(int(j.id))
						removal.clear()
					else:
						_cancel_removal()
					catalog.ready.clear()
					check_presence = true
				return true
			if not _synced:
				return true
			if t == "inventory126":
				catalog.ready.clear()
				if bin.is_empty() and not j.has("revision126") and project.inventory(j, applier) and catalog.admit(self, j):
					catalog.flush_pending(self)
					catalog.maintain(self, int(Time.get_unix_time_from_system()))
					if not catalog.current(self) or not _catalog_send(catalog.ready):
						return false
			elif j.has("revision126") and project.apply(j, bin, applier):
				catalog.capture(self, j, bin)
			return true
		if t == "sync":
			_cancel_removal()
			catalog.ready.clear()
			catalog.reset_pending()
			project.display.reset()
		if _stage == null and _synced:
			if j.has("id"):
				if not _integer(j.id, 1, 9007199254740991):
					return true
				var id := int(j.id)
				if not removal.is_empty() and removal.owner == str(id):
					return true
				if t == "object" and not applier.objects.has(id):
					catalog.ready.clear()
				if applier.root.get_meta(ProjectSync.UNLINKED, {}).has(str(id)):
					return true
				if t == "object" and applier.root.get_meta(ProjectSync.PRESENT, {}).has(str(id)) and not project.owned(applier, id):
					check_presence = true
					return true
				if project.deleted(applier, id) or (applier.objects.has(id) and not project.owned(applier, id)):
					return true
				if t == "object" and applier.kinds.get(id, j.get("kind", "empty")) != j.get("kind", "empty"):
					return false
				if t in ["mesh", "deform", "object"]:
					project.display.clear(id)
			if t in ["material", "texture"]:
				project.display.reset()
	# Revisioned previews and controls are never ordinary scene updates.
	# A skipped snapshot member would leave an incomplete replacement.
	var legacy_feature: bool = j.has("feature") and t != "ll125" and not str(t).begins_with("ll125_")
	if j.has("revision126") or j.get("type") == "revision126" or t == "revision126" or legacy_feature:
		if _stage != null or t == "sync":
			_cancel_stage()
			return false
		return true
	if t == "ll125" and j.has("ready"):
		return _announce(j)
	if t == "sync":
		if _stage != null or not _integer(j.get("objects"), 0, 100000):
			return false
		_expected = int(j.objects)
		_stage_bytes = 0
		_holder = Node.new()
		_stage = Applier.new(_holder)
		_stage.root.set_meta("blendity_scene", str(j.get("scene", "")))
	if _stage != null:
		_stage_bytes += stream.frame_bytes
		if _stage_bytes > (256 << 20):
			return false
	var target = _stage if _stage != null else applier
	if _stage == null and not _synced:
		return t != "sync_end"
	if t == "ll125" or str(t).begins_with("ll125_"):
		if binding.is_empty() or j.get("peer") != peer_id or j.get("scene") != binding.scene or j.get("session") != binding.session:
			return true
		if t == "ll125_chunk" and _handlers.has("materials") and _stage == null:
			var failure := bulk.chunk(j, bin)
			return failure.is_empty() or _receipt(failure, failure.feature, false)
		var feature = j.get("feature")
		if t == "ll125_material" and feature == null:
			feature = "materials"
		if t in ["ll125_material", "ll125_materials"] and feature != "materials":
			return true
		if _handlers.has(feature) and j.get("v", 1) == 1 and j.get("version", 1) == 1:
			if feature == "edits":
				if _stage == null and bin.is_empty():
					_handlers.edits.receive_edit(target, j)
				return true
			# Only the committed scene can acknowledge an application.
			var applied := false
			var group: bool = t == "ll125_lights" and j.get("body") is Dictionary \
					and j.body.get("type") == "probe_group"
			var group_supported: bool = feature == "lights" and _handlers.has("probes") and _handlers.has("lighting126")
			if _stage == null and (not group or group_supported):
				applied = is_same(_handlers[feature].ll125_receive(target, j, bin), true)
			if applied and feature in ["materials", "lights"]:
				bulk.changed()
			if connected():
				return _receipt(j, feature, applied)
		return true
	if t == "object":
		if not _integer(j.get("id"), 1, 9007199254740991):
			return false
		if _stage != null and (target.objects.size() >= _expected or target.objects.has(int(j.id))):
			return false
	if t == "sync_end" and (_stage == null or target.objects.size() != _expected):
		return false
	if _stage == null and t in ["object","transform","delete","light","world","texture","material"]:
		bulk.changed()
	if not target.apply(j, bin):
		# Failed geometry cannot invalidate managed material revisions or
		# replace the live scene with an incomplete staged snapshot.
		return _stage == null or t == "deform"
	if not project.pair.is_empty():
		if t == "object":
			target.objects[int(j.id)].set_meta(ProjectSync.SCOPE, project.pair)
			ProjectSync.note_owner(target, int(j.id))
		if t == "material" and ProjectSync.token(j.get("material126")):
			target.materials[int(j.key)].set_meta("blendity_material126", j.material126)
		if t == "sync_end" and _pause_missing(true):
			return true
		if t == "sync_end" and not project.prepare(applier, _stage):
			_cancel_stage()
			return false
	if _stage == null and t in ["mesh", "deform"]:
		bulk.changed()
	if t == "mesh" and target.mesh_assets != null:
		target.mesh_assets.ll125_applied(target, j)
	if t == "sync_end":
		_commit_stage()
	for handler in _modules:
		if handler.has_method("ll125_applied"):
			handler.ll125_applied(target, j)
	return true


func _receipt(j: Dictionary, feature: String, applied: bool) -> bool:
	var owner := str(j.get("owner", j.get("id", "")))
	var revision := str(j.get("revision", ""))
	if not owner.is_valid_int() or not revision.is_valid_int() or owner.length() > 20 or revision.length() > 20:
		return true
	var ack := binding.merged({"t":"ll125_ack", "feature":feature, "v":1, "version":1,
		"owner":owner, "revision":revision, "status":"applied" if applied else "rejected"})
	_receipts.append_array((JSON.stringify(ack) + "\n").to_utf8_buffer())
	return _receipts.size() <= 65536 and _flush_receipts()


func _flush_receipts() -> bool:
	if _receipts.is_empty():
		return true
	var result := peer.put_partial_data(_receipts)
	if result[0] != OK:
		return false
	_receipts = _receipts.slice(result[1])
	return true


func edits_ready() -> bool:
	return connected() and _synced and _stage == null and not binding.is_empty() and _handlers.has("edits")


func stage_transform(node: Node3D, history: Object) -> bool:
	return edits_ready() and _handlers.edits.stage_transform(node, history)


func send_transform() -> bool:
	if not edits_ready() or not _receipts.is_empty():
		return false
	var proposal: Dictionary = _handlers.edits.proposal()
	if proposal.is_empty():
		return false
	proposal.merge(binding)
	proposal.merge({"t":"ll125_proposal","feature":"edits","v":1})
	_receipts = (JSON.stringify(proposal) + "\n").to_utf8_buffer()
	if not _flush_receipts():
		disconnect_link("Transform proposal write failed")
		return false
	return true


func edit_status() -> String:
	return _handlers.edits.result if edits_ready() else ""


func _pause_missing(snapshot := false) -> bool:
	missing_owners = ProjectSync.missing_local(applier)
	if missing_owners.is_empty():
		return false
	if project.automatic():
		if snapshot:
			missing_owners.clear()
			return false
		var port := peer.get_connected_port()
		connect_to(port)
		return true
	var two_way := project.mode == "two_way"
	hold()
	status = "Missing local owners %s. Restore from Blendity or unlink here." % str(missing_owners.slice(0, 8))
	if two_way:
		status += " Reverse deletion unavailable. Source preserved."
	return true


func decide_missing(unlink: bool) -> void:
	if peer != null or not ProjectSync.resolve_local(applier, missing_owners, unlink):
		status = "Local ownership changed. Reconnect to check again."
		return
	missing_owners.clear()
	held = false
	if not try_auto_connect():
		connect_to(40100)


func _catalog_send(frame: Dictionary) -> bool:
	if not connected() or peer.get_status() != StreamPeerTCP.STATUS_CONNECTED:
		return false
	_receipts.append_array((JSON.stringify(frame) + "\n").to_utf8_buffer())
	return _flush_receipts()


# Only this undoable local action can originate a reverse request.
func remove_selected(node: Node) -> bool:
	if not connected() or undo_manager == null or not removal.is_empty() or project.mode != "two_way":
		return false
	if not is_instance_valid(node) or not catalog.current(self) or not Catalog.unique(applier):
		return false
	var id = node.get_meta("blendity_id", 0)
	if not id is int or applier.objects.get(id) != node or not catalog.ready_owner(self, str(id)):
		return false
	if node.get_child_count(true) != 0 or node.owner != scene_owner or node.get_parent() != applier.root:
		return false
	var event := catalog.reserve_event(project.pair)
	if event.is_empty():
		return false
	removal = {"node":node, "owner":str(id), "event":event, "ready":catalog.ready.duplicate(), "sent":false}
	undo_manager.create_action("Remove linked object locally", UndoRedo.MERGE_DISABLE, scene_owner)
	undo_manager.add_do_method(applier.root, "remove_child", node)
	undo_manager.add_undo_method(applier.root, "add_child", node)
	undo_manager.add_undo_method(applier.root, "move_child", node, node.get_index())
	undo_manager.add_undo_method(node, "set_owner", scene_owner)
	undo_manager.add_undo_reference(node)
	undo_manager.commit_action()
	return _pending_current()


func _pending_current() -> bool:
	if removal.is_empty() or not catalog.current(self) or removal.ready != catalog.ready or project.mode != "two_way":
		return false
	var n = removal.node
	if not is_instance_valid(n) or n.get_parent() != null or applier.objects.get(int(removal.owner)) != n:
		return false
	return n.get_meta(ProjectSync.SCOPE, "") == project.pair and str(n.get_meta("blendity_id", 0)) == removal.owner


func _cancel_removal() -> void:
	if not removal.is_empty() and removal.sent:
		if not _catalog_send(removal.ready.merged({"action":"cancel", "owner":removal.owner, "event":removal.event}, true)):
			hold()
	removal.clear()


func confirm_reverse(ticket: Dictionary) -> void:
	if not _pending_current() or ticket != removal or removal.sent or ProjectSync.missing_local(applier) != [removal.owner]:
		status = "Local removal changed. Source request declined."
		return
	for other in applier.root.find_children("*", "", true, false):
		if str(other.get_meta("blendity_id", 0)) == removal.owner:
			status = "Duplicate local ID. Source request declined."
			return
	var frame: Dictionary = removal.ready.merged({"action":"reverse", "owner":removal.owner, "event":removal.event}, true)
	if not _catalog_send(frame):
		hold()
		return
	removal.sent = true
	status = "Waiting for separate confirmation in Blendity. Undo here or disconnect to stop waiting."


func keep_source() -> void:
	_cancel_removal()
	check_presence = true
