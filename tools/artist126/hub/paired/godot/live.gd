# SPDX-License-Identifier: GPL-2.0-or-later
extends SceneTree

const Sync := preload("res://addons/blendity_livelink/project_sync.gd")
const Catalog := preload("res://addons/blendity_livelink/project_catalog.gd")
const Applier := preload("res://addons/blendity_livelink/link_applier.gd")


class Observer extends "res://addons/blendity_livelink/link_client.gd":
	var offer := {}
	var inventory_frame := {}
	var sent := {}

	func receive(j: Dictionary, bin: PackedByteArray) -> bool:
		if j.get("t") in ["delete", "restore126"] or j.get("revision126", {}).get("op") == "delete":
			return false
		if j.get("t") == "sync126":
			if j.get("mode") != "protect":
				return false
			offer = j.duplicate(true)
		if j.get("t") == "inventory126":
			inventory_frame = j.duplicate(true)
		return super.receive(j, bin)

	func _catalog_send(message: Dictionary) -> bool:
		if message.action != "ready" or not super._catalog_send(message):
			return false
		sent = message.duplicate(true)
		return true


func _initialize() -> void:
	run.call_deferred()


func owners(app: Applier) -> Array:
	if not Catalog.unique(app):
		return []
	var ids := []
	for id in app.objects:
		if not Sync.owned(app, id):
			return []
		ids.append(str(id))
	ids.sort()
	return ids


func run() -> void:
	var info: Dictionary = JSON.parse_string(OS.get_environment("PAIR_CONNECT"))
	if OS.has_environment("PAIR_LOCAL") or info.mode != "protect" \
			or ProjectSettings.get_setting("application/config/name") != "Room" + info.run:
		quit(2)
		return
	ProjectSettings.set_setting(Sync.PAIR, info.pair126)
	ProjectSettings.set_setting(Sync.ARCHIVE, false)
	ProjectSettings.set_setting(Catalog.EXPIRE, false)
	var holder := (load("res://trial.tscn") as PackedScene).instantiate()
	root.add_child(holder)
	var client := Observer.new()
	client.auto_connect = false
	client.change_scene(holder)
	if not client.connect_to(int(info.port)):
		quit(2)
		return
	while client.peer != null:
		client.poll()
		if client.catalog.current(client) and client.sent == client.catalog.ready and client._receipts.is_empty():
			var report := {"run":info.run, "sync":client.offer, "inventory":client.inventory_frame,
				"ready":client.sent, "owners":owners(client.applier)}
			client.hold()
			var packed := PackedScene.new()
			if packed.pack(holder) != OK or ResourceSaver.save(packed, "user://room.tscn") != OK:
				break
			holder.free()
			var saved := ResourceLoader.load("user://room.tscn", "PackedScene", ResourceLoader.CACHE_MODE_IGNORE) as PackedScene
			var copy := saved.instantiate()
			root.add_child(copy)
			var reopened := Applier.new(copy, copy)
			report.reopened = owners(reopened)
			report.scope = reopened.root.get_meta(Sync.SCOPE, "")
			report.revision = reopened.root.get_meta(Sync.INVENTORY, {}).get("revision")
			print("ROOM1333 ", JSON.stringify(report))
			quit()
			return
		await process_frame
	print(client.status)
	quit(2)
