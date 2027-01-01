# SPDX-License-Identifier: GPL-2.0-or-later
# Scratch project only. godot --headless --path <copy> --script res://project_sync_test.gd
extends "res://scene126_test.gd"

const Sync := preload("res://addons/blendity_livelink/project_sync.gd")
const PAIR := "project/branch/" + SCENE
const SCOPE := {"project":"project", "branch":"branch", "scene":SCENE}
const PAINT := {"t":"material", "key":31, "material126":"paint", "name":"Paint",
	"maps":{"Base Map":{"texture":51, "non_color":false}},
	"gltf":{"pbrMetallicRoughness":{"roughnessFactor":0.25}}}


func packet(client: Client, kind: String) -> Dictionary:
	return {"t":kind, "peer":client.peer_id, "session":"socket1"}


func change(client: Client, kind: String, component: String, op: String, number: String) -> Dictionary:
	var j := packet(client, kind)
	j.revision126 = SCOPE.merged({"type":"revision126", "object":str(ID), "asset":"",
		"revision":number, "component":component, "op":op})
	if kind == "mesh":
		j.merge({"id":ID, "topology":"new", "verts":6})
	elif kind == "texture":
		j.merge({"key":51, "format":"png", "name":op, "width":4, "height":4, "non_color":false})
		j.revision126.asset = "material_paint"
	else:
		j.merge({"id":ID, "mode":client.project.mode})
	return j


func connect_pair(client: Client, mode: String) -> bool:
	ProjectSettings.set_setting(Sync.PAIR, PAIR)
	var hello := client._hello()
	var offer = JSON.parse_string(hello.get_string_from_utf8())
	if not check(offer is Dictionary and hello.size() <= 512 and offer.get("pair126") == PAIR
			and offer.get("png126") == true and "geometry126=1" in offer.ll125
			and "auto127=1" in offer.ll125 and "enforce127=1" in offer.ll125
			and "history127=1" in offer.ll125, "offer local pair, PNG, import modes and history"):
		return false
	var start := packet(client, "sync126").merged(SCOPE).merged({"mode":mode})
	check(not send(client, start), "no pairing before session announcement")
	send(client, packet(client, "ll125").merged({"v":1, "ready":true, "scene":SCENE}))
	for field in ["project", "branch", "scene", "session", "peer"]:
		var wrong := start.duplicate()
		wrong[field] = "foreign"
		check(not send(client, wrong), "reject foreign handshake " + field)
	return check(send(client, start), "accept local scope and negotiated socket")


func snapshot(client: Client) -> bool:
	return check(send(client, {"t":"sync", "scene":"Display Name", "objects":1})
		and send(client, PAINT) and send(client, {"t":"material","key":32,"name":"Trim"})
		and send(client, OBJECT) and mesh(client, [0, 1], "initial")
		and send(client, {"t":"sync_end"}) and owned_node(client) != null,
		"commit native snapshot with independent scene display name")


func legacy(client: Client) -> void:
	ProjectSettings.set_setting(Sync.PAIR, "")
	var offer: Dictionary = JSON.parse_string(client._hello().get_string_from_utf8())
	check(not offer.has("pair126") and "geometry126" not in str(offer.get("ll125")), "unpaired hello")
	send(client, packet(client, "sync126").merged(SCOPE).merged({"mode":"automatic"}))
	if not snapshot(client):
		return
	var wall := owned_node(client)
	var exact := wall.mesh
	send(client, change(client, "mesh", "mesh", "preview", "1"), glb([1]))
	check(wall.mesh == exact and client.project.display.active.is_empty(), "remote cannot enable previews")
	check(mesh(client, [1], "legacy") and wall.mesh != exact, "legacy exact update still works")


func geometry(client: Client, wall: MeshInstance3D) -> void:
	var exact := wall.mesh
	var preview := change(client, "mesh", "mesh", "preview", "9")
	var payload := glb([1, 0])
	var invalid_restore := preview.merged({"history127":true, "meshSource":"mesh_" + str(ID), "instanceMode":"follow"})
	send(client, invalid_restore, payload)
	check(client.project.display.active.is_empty() and wall.mesh == exact, "a preview cannot restore history")
	invalid_restore = change(client, "mesh", "mesh", "final", "8").merged(
			{"history127":true, "meshSource":"mesh_18", "instanceMode":"follow"})
	send(client, invalid_restore, payload)
	check(wall.mesh == exact, "a different source cannot restore history")
	for field in ["project", "branch", "scene", "object", "session", "peer"]:
		var wrong := preview.duplicate(true)
		if field in ["session", "peer"]:
			wrong[field] = "foreign"
		else:
			wrong.revision126[field] = "18"
		send(client, wrong, payload)
		check(client.project.display.active.is_empty() and wall.mesh == exact, "ignore foreign " + field)
	for op in ["preview", "final"]:
		var unknown := change(client, "mesh", "mesh", op, "8")
		unknown.verts = 9
		send(client, unknown, glb([2]))
		check(client.project.display.active.is_empty() and wall.mesh == exact, "reject unmapped slot " + op)
	var body := StaticBody3D.new()
	wall.add_child(body)
	body.owner = client.scene_owner
	send(client, preview, payload)
	var proxy := client.project.display.active.get(ID) as MeshInstance3D
	if not check(proxy != null and proxy.owner == null and proxy.get_parent() == wall
			and material_at(proxy, 0) == "Trim" and material_at(proxy, 1) == "Paint"
			and wall.mesh == exact and body.get_parent() == wall, "preview changes display only"):
		return
	channels(proxy)
	var packed := PackedScene.new()
	if check(packed.pack(client.scene_owner) == OK, "pack during preview"):
		var saved := packed.instantiate()
		var copy := saved.find_child(String(wall.name), true, false) as MeshInstance3D
		check(copy != null and copy.get_child_count(true) == 1 and position_at(copy, 0) == Vector3.ZERO,
			"saved scene contains exact geometry and body without proxy")
		saved.free()
	body.free()
	send(client, change(client, "mesh", "mesh", "final", "9"), payload)
	check(not is_instance_valid(proxy) and wall.mesh != exact and material_at(wall, 0) == "Trim",
		"same revision exact replacement follows source slots")
	channels(wall)
	exact = wall.mesh
	for number in ["8", "9", "09", "18446744073709551616"]:
		send(client, change(client, "mesh", "mesh", "final", number), glb([0]))
		check(wall.mesh == exact, "ignore replay or invalid revision " + number)
	send(client, change(client, "mesh", "mesh", "preview", "10"), glb([0]))
	send(client, change(client, "mesh", "mesh", "cancel", "10"))
	send(client, change(client, "mesh", "mesh", "final", "10"), glb([0]))
	check(client.project.display.active.is_empty() and wall.mesh == exact, "cancel blocks delayed final")


func pixels(client: Client, wall: MeshInstance3D) -> void:
	var paint := wall.get_surface_override_material(1) as StandardMaterial3D
	if not check(paint != null and is_equal_approx(paint.roughness, 0.25)
			and paint.get_meta("blendity_material126", "") == "paint", "transfer material and persistent token"):
		return
	var image := Image.create(4, 4, false, Image.FORMAT_RGBA8)
	image.fill(Color(0, 1, 0, 0.5))
	var png := image.save_png_to_buffer()
	var j := change(client, "texture", "map_5_paint_Base_Map", "preview", "11")
	for field in ["asset", "component", "key", "non_color", "width"]:
		var wrong := j.duplicate(true)
		if field in ["asset", "component"]:
			wrong.revision126[field] = "foreign"
		elif field == "non_color":
			wrong[field] = true
		else:
			wrong[field] = 52
		send(client, wrong, png)
		check(client.project.display.active.is_empty() and paint.albedo_texture == null,
			"reject mismatched texture " + field)
	send(client, j, png)
	var proxy := client.project.display.active.get(ID) as MeshInstance3D
	if not check(proxy != null, "PNG preview on bound material"):
		return
	var shown := proxy.get_surface_override_material(1) as StandardMaterial3D
	check(shown != null and shown.albedo_texture != null and paint.albedo_texture == null
		and material_at(proxy, 0) == "Trim", "preview follows reordered surface without editing saved material")
	j.revision126.op = "final"
	j.name = "full"
	send(client, j, png)
	check(not is_instance_valid(proxy) and paint.albedo_texture != null
		and paint.albedo_texture.resource_name == "full", "exact PNG replaces preview")
	if paint.albedo_texture != null:
		var pixels_back := paint.albedo_texture.get_image()
		check(pixels_back != null and absf(pixels_back.get_pixel(0, 0).a - 0.5) < 0.01, "PNG preserves alpha")
	send(client, PAINT.merged({"material126":"changed"}, true))
	check(paint.albedo_texture == null, "rebound token does not inherit old PNG")
	var exact := paint.albedo_texture
	j.revision126.revision = "12"
	send(client, j, png)
	check(paint.albedo_texture == exact, "reused session key cannot receive old material pixels")


func recovery(client: Client, wall: MeshInstance3D, archive: bool) -> void:
	client._base_total = 1
	client._attempted.clear()
	var foreign := change(client, "mesh", "mesh", "final", "20")
	foreign.session = "foreign"
	send(client, foreign, glb([1]))
	check(client._attempted.is_empty(), "another session cannot consume the pending base")
	var mode: String = client.project.mode
	var visibility := mode == "protect" or not archive
	var exact := wall.mesh
	send(client, {"t":"delete", "id":ID})
	if not check(owned_node(client) == wall, "bare delete cannot remove paired owner"):
		return
	send(client, change(client, "delete", "root", "delete", "20"))
	check(client._base_total == -1, "paired deletion retires the initial count")
	check(wall.visible == visibility and wall.mesh == exact, "%s respects local archival %s" % [mode, archive])
	send(client, change(client, "restore126", "root", "restore", "19"))
	send(client, change(client, "mesh", "mesh", "final", "21"), glb([1]))
	mesh(client, [1], "late")
	check(wall.visible == visibility and wall.mesh == exact, "stale restore and late delivery cannot resurrect")
	send(client, change(client, "restore126", "root", "restore", "22"))
	send(client, change(client, "mesh", "mesh", "final", "21"), glb([1]))
	check(wall.visible and wall.mesh == exact, "restore reveals owner and fences old geometry")
	send(client, change(client, "mesh", "mesh", "final", "23"), glb([1]))
	check(wall.mesh != exact, "new exact geometry allowed after restore")
	var notes := Node3D.new()
	notes.name = "ArtistNotes"
	wall.add_child(notes)
	notes.owner = client.scene_owner
	send(client, change(client, "delete", "root", "delete", "24"))
	check(wall.visible and notes.get_parent() == wall, "never archive a local child")
	var inventory := packet(client, "inventory126").merged(SCOPE).merged({
		"mode":mode, "revision":"10", "objects":["42"]})
	send(client, inventory)
	send(client, inventory.merged({"revision":"9", "objects":[]}, true))
	send(client, inventory.merged({"revision":"11", "objects":["17", "17"]}, true))
	var report: Dictionary = client.applier.root.get_meta(Sync.INVENTORY, {})
	check(report.get("revision") == "10" and report.get("missing") == ["42"]
		and report.get("retained") == ["17"], "track both inventory differences and ignore stale or duplicate source")
	check(send(client, {"t":"sync", "scene":"Display Name", "objects":0})
		and send(client, {"t":"sync_end"}) and owned_node(client) == wall
		and notes.get_parent() == wall and notes.owner == client.scene_owner,
		"missing owner survives snapshot with local child")
	exact = wall.mesh
	send(client, change(client, "mesh", "mesh", "final", "25"), glb([0]))
	check(wall.mesh == exact, "replacement snapshot remembers deletion")
	check(send(client, {"t":"sync", "scene":"Display Name", "objects":2})
		and send(client, OBJECT) and mesh(client, [0], "stale")
		and send(client, {"t":"object", "id":42, "kind":"empty", "name":"Healthy"})
		and send(client, {"t":"sync_end"}) and client.applier.objects.has(42)
		and owned_node(client) == wall and wall.mesh == exact and notes.get_parent() == wall,
		"stale snapshot owner cannot resurrect or block healthy owners")


func progress_case() -> void:
	var host := Node3D.new()
	root.add_child(host)
	var receiver := attach(host)
	check(begin(receiver) and receiver.import_progress() == "Registering objects 1 / 1", "registration is distinct from mesh application")
	check(send(receiver, {"t":"sync_end", "baseMeshes":1}) and receiver.import_progress() == "Meshes applied 0 / 1", "delayed mesh")
	receiver.note_editor_input()
	check(receiver.import_budget_ms() < Client.BUDGET_MS, "interactive initial import yields")
	check(mesh(receiver, [0], "first") and mesh(receiver, [0], "repeat") and receiver.import_progress() == "Meshes applied 1", "count unique meshes")
	check(receiver.import_budget_ms() == Client.BUDGET_MS, "ordinary saves keep previous budget")
	host.free()
	host = Node3D.new()
	root.add_child(host)
	receiver = attach(host)
	check(begin(receiver) and send(receiver, {"t":"sync_end","baseMeshes":1}), "second room")
	receiver.note_editor_input()
	send(receiver, {"t":"mesh","id":ID}, PackedByteArray([0]))
	check(receiver.import_budget_ms() == Client.BUDGET_MS and "unconfirmed" in receiver.import_progress(), "rejected mesh releases adaptive budget")
	host.free()


func run() -> void:
	progress_case()
	var pair_before = ProjectSettings.get_setting(Sync.PAIR, null)
	var archive_before = ProjectSettings.get_setting(Sync.ARCHIVE, null)
	var holder := Node3D.new()
	root.add_child(holder)
	legacy(attach(holder))
	holder.free()
	for config in [["protect", true], ["automatic", false], ["automatic", true], ["two_way", true]]:
		holder = Node3D.new()
		root.add_child(holder)
		ProjectSettings.set_setting(Sync.ARCHIVE, config[1])
		var client := attach(holder)
		if connect_pair(client, config[0]) and snapshot(client):
			var wall := owned_node(client)
			if config[0] == "protect":
				geometry(client, wall)
				pixels(client, wall)
			recovery(client, wall, config[1])
		holder.free()
	holder = Node3D.new()
	root.add_child(holder)
	var delayed := attach(holder)
	if connect_pair(delayed, "protect"):
		check(begin(delayed) and send(delayed, {"t":"sync_end","baseMeshes":1}), "paired delayed base")
		delayed.note_editor_input()
		send(delayed, {"t":"mesh","id":ID}, PackedByteArray([0]))
		check(delayed.import_budget_ms() == Client.BUDGET_MS and "unconfirmed" in delayed.import_progress(),
			"paired ordinary rejection ends initial scheduling")
	holder.free()
	holder = Node3D.new()
	root.add_child(holder)
	var rename_client := attach(holder)
	if connect_pair(rename_client, "protect") and snapshot(rename_client):
		var local := StandardMaterial3D.new()
		var note := Node3D.new()
		owned_node(rename_client).material_override = local
		owned_node(rename_client).add_child(note)
		note.owner = holder
		check(send(rename_client, {"t":"sync", "scene":"Renamed Room", "objects":1})
			and send(rename_client, OBJECT) and send(rename_client, {"t":"sync_end"})
			and owned_node(rename_client).material_override == local
			and note.get_parent() == owned_node(rename_client), "pair preserves artist data through display rename")
	holder.free()
	var auto_before = ProjectSettings.get_setting(Sync.AUTO, null)
	ProjectSettings.set_setting(Sync.AUTO, false)
	for unlink in [false, true]:
		holder = Node3D.new()
		root.add_child(holder)
		var client := attach(holder)
		if connect_pair(client, "protect") and snapshot(client):
			owned_node(client).free()
			check(client._pause_missing() and client.held and client.missing_owners == ["17"], "local removal pauses")
			check(not Sync.resolve_local(client.applier, ["18"], true), "reject stale local choice")
			check(Sync.resolve_local(client.applier, ["17"], unlink), "apply local decision")
			client = attach(holder)
			if connect_pair(client, "protect"):
				send(client, {"t":"sync", "scene":"Room", "objects":1})
				send(client, OBJECT)
				check(send(client, {"t":"sync_end"}) and client.applier.objects.has(ID) != unlink,
					"reconnect respects restore or unlink")
				check(Sync.missing_local(client.applier).is_empty(), "local choice resolved")
				client.project.mode = "automatic"
				check(not client.project.automatic(), "remote cannot enable automatic restore alone")
				ProjectSettings.set_setting(Sync.AUTO, true)
				check(client.project.automatic(), "both settings permit automatic restore")
				ProjectSettings.set_setting(Sync.AUTO, false)
		holder.free()
	ProjectSettings.set_setting(Sync.AUTO, auto_before)
	ProjectSettings.set_setting(Sync.PAIR, pair_before)
	ProjectSettings.set_setting(Sync.ARCHIVE, archive_before)
	print("1290 ", checks, " checks, ", failures, " failures")
	quit(int(failures > 0 or checks < 50))
