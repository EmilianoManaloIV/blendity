# SPDX-License-Identifier: GPL-2.0-or-later
# Run in a scratch copy: godot --headless --path <copy> --script res://scene126_test.gd
extends SceneTree

const Applier := preload("res://addons/blendity_livelink/link_applier.gd")
const Client := preload("res://addons/blendity_livelink/link_client.gd")
const ID := 17
const SCENE := "scene126-fixture"
const OBJECT := {"t": "object", "id": ID, "kind": "mesh", "name": "Wall",
	"materials": [31, 32], "position": [10, 0, 0]}
const LOCAL := "Artist blue"

var checks := 0
var failures := 0


func _initialize() -> void:
	run.call_deferred()


func check(ok: bool, label: String) -> bool:
	checks += 1
	print(("PASS " if ok else "FAIL ") + label)
	if not ok:
		failures += 1
	return ok


func frame(j: Dictionary, bin := PackedByteArray()) -> PackedByteArray:
	var header := j.duplicate()
	if not bin.is_empty():
		header.bin = bin.size()
	var data := (JSON.stringify(header) + "\n").to_utf8_buffer()
	data.append_array(bin)
	return data


func send(client: Client, j: Dictionary, bin := PackedByteArray()) -> bool:
	client.stream.feed(frame(j, bin))
	var message = client.stream.next_message()
	return message != null and client.receive(message[0], message[1])


func attach(holder: Node3D) -> Client:
	var client := Client.new()
	client.change_scene(holder)
	client.applier = Applier.new(holder, holder)
	return client


func begin(client: Client) -> bool:
	return send(client, {"t": "sync", "scene": SCENE, "objects": 1}) and send(client, OBJECT)


func materials(client: Client) -> void:
	send(client, {"t": "material", "key": 31, "name": "Wall paint"})
	send(client, {"t": "material", "key": 32, "name": "Wall trim"})


func mesh(client: Client, order: Array, topology: String) -> bool:
	return send(client, {"t": "mesh", "id": ID, "topology": topology, "verts": 6}, glb(order))


func owned_node(client: Client) -> MeshInstance3D:
	return client.applier.objects.get(ID) as MeshInstance3D


func material_at(node: MeshInstance3D, index: int) -> String:
	if node == null or node.get_surface_override_material_count() <= index:
		return ""
	var material := node.get_surface_override_material(index)
	return material.resource_name if material != null else ""


func position_at(node: MeshInstance3D, surface: int) -> Vector3:
	if node.mesh == null or node.mesh.get_surface_count() <= surface:
		return Vector3.INF
	return node.mesh.surface_get_arrays(surface)[Mesh.ARRAY_VERTEX][0]


func channels(node: MeshInstance3D) -> void:
	for surface in 2:
		var arrays := node.mesh.surface_get_arrays(surface)
		var normal = arrays[Mesh.ARRAY_NORMAL]
		var uv = arrays[Mesh.ARRAY_TEX_UV]
		var uv2 = arrays[Mesh.ARRAY_TEX_UV2]
		var tangent = arrays[Mesh.ARRAY_TANGENT]
		check(normal is PackedVector3Array and normal.size() == 3 and normal[0].distance_to(Vector3.BACK) < 0.002,
			"surface %d native normal" % surface)
		check(uv is PackedVector2Array and uv.size() == 3 and uv[2].distance_to(Vector2(0, 1)) < 0.002,
			"surface %d UV0" % surface)
		check(uv2 is PackedVector2Array and uv2.size() == 3 and uv2[2].distance_to(Vector2(0.25, 0.75)) < 0.002,
			"surface %d independent UV2" % surface)
		check(tangent is PackedFloat32Array and tangent.size() == 12
			and Vector3(tangent[0], tangent[1], tangent[2]).distance_to(Vector3.RIGHT) < 0.002
			and is_equal_approx(tangent[3], -1.0), "surface %d tangent and handedness" % surface)


func initial(client: Client, collider: Dictionary) -> bool:
	if not check(begin(client), "open snapshot for owner 17"):
		return false
	materials(client)
	if not check(mesh(client, [0, 1], "a"), "receive the two-surface GLB"):
		return false
	send(client, collider)
	if not check(send(client, {"t": "sync_end"}), "publish complete snapshot"):
		return false
	var wall := owned_node(client)
	if not check(wall != null and wall.mesh != null and wall.mesh.get_surface_count() == 2,
		"native wall with two surfaces"):
		return false
	check(wall.owner == client.scene_owner and wall.position == Vector3(10, 0, 0), "scene owner and node transform")
	check(material_at(wall, 0) == "Wall paint" and material_at(wall, 1) == "Wall trim", "sender materials per slot")
	channels(wall)
	return true


func geometry_updates(client: Client, wall: MeshInstance3D) -> void:
	send(client, {"t": "lod", "id": ID, "screen": [0.5, 0.25], "ratio": [1, 0.5], "cull": false})
	send(client, {"t": "lodmesh", "id": ID, "level": 1, "topology": "lod-a", "verts": 6}, glb([1]))
	var level := Applier._part(wall, "lod", 1) as MeshInstance3D
	check(level != null and level.mesh != null and level.mesh.get_surface_count() == 1
		and material_at(level, 0) == "Wall trim", "sparse LOD uses slot 1 material at surface index 0")
	var saved := wall.mesh
	var header := {"t": "deform", "id": ID, "topology": "a", "verts": 6}
	var posed := PackedFloat32Array([-0.25, 0, 0, 1, 0, 0, 0, 1, 0, 2, 0, 0, 3, 0, 0, 2, 1, 0]).to_byte_array()
	var invalid := posed.duplicate()
	invalid.encode_float(0, NAN)
	send(client, header, invalid)
	check(saved == wall.mesh, "NaN deform preserves prior mesh")
	send(client, header, posed.slice(0, posed.size() - 4))
	check(saved == wall.mesh, "truncated deform preserves prior mesh")
	header.topology = "old"
	send(client, header, posed)
	check(saved == wall.mesh, "wrong topology preserves prior mesh")
	header.topology = "a"
	send(client, header, posed)
	check(position_at(wall, 0).is_equal_approx(Vector3(-0.25, 0, 0))
		and material_at(wall, 0) == LOCAL, "drag updates vertices and keeps local override")
	send(client, {"t": "mesh", "id": ID, "topology": "broken", "verts": 6}, glb([0, 1]).slice(0, 25))
	check(position_at(wall, 0).is_equal_approx(Vector3(-0.25, 0, 0)), "corrupt live GLB preserves last good mesh")
	mesh(client, [1, 0], "b")
	check(position_at(wall, 0).is_equal_approx(Vector3(2, 0, 0)) and material_at(wall, 0) == "Wall trim"
		and position_at(wall, 1).is_equal_approx(Vector3.ZERO) and material_at(wall, 1) == LOCAL,
		"full replacement restores original geometry and follows slots after reorder")
	check(material_at(level, 0) == "Wall trim", "sparse LOD keeps slot 1 after base surface reorder")
	mesh(client, [1], "c")
	check(wall.mesh.get_surface_count() == 1 and material_at(wall, 0) == "Wall trim",
		"removing a surface does not move its override onto its neighbor")


func revision_controls(client: Client, wall: MeshInstance3D, notes: Node3D) -> bool:
	var revision := {"type": "revision126", "project": "p1", "branch": "b1", "scene": SCENE,
		"object": str(ID), "component": "mesh", "asset": "mesh1", "revision": "42", "op": "preview"}
	var preview := {"t": "mesh", "id": ID, "topology": "preview", "verts": 6, "revision126": revision}
	var payload := glb([0])
	var confirmed := wall.mesh
	send(client, preview, payload)
	check(wall.mesh == confirmed, "valid unnegotiated preview GLB cannot replace committed geometry")
	var deletion := revision.duplicate()
	deletion.merge({"component": "root", "asset": "", "revision": "44", "op": "delete"}, true)
	send(client, {"t": "delete", "id": ID, "revision126": deletion})
	if not check(is_instance_valid(wall) and owned_node(client) == wall and notes.get_parent() == wall,
		"unnegotiated deletion keeps the linked owner and local child"):
		return false
	if not check(begin(client), "open snapshot before revision check"):
		return false
	check(not send(client, preview, payload), "unnegotiated preview rejects staged snapshot")
	check(not send(client, {"t": "sync_end"}), "tail cannot publish discarded snapshot")
	return check(owned_node(client) == wall and wall.mesh == confirmed and notes.get_parent() == wall,
		"discarded snapshot keeps committed geometry and local child")


func reopen(holder: Node3D) -> Node3D:
	var packed := PackedScene.new()
	if not check(packed.pack(holder) == OK, "pack scene"):
		return null
	var path := "user://scene126-%d-%d.tscn" % [OS.get_process_id(), Time.get_ticks_usec()]
	if not check(ResourceSaver.save(packed, path) == OK, "write scene to disposable file"):
		return null
	holder.free()
	var restored := ResourceLoader.load(path, "PackedScene", ResourceLoader.CACHE_MODE_IGNORE) as PackedScene
	DirAccess.remove_absolute(ProjectSettings.globalize_path(path))
	if not check(restored != null, "reopen scene from disk"):
		return null
	var scene := restored.instantiate() as Node3D
	root.add_child(scene)
	return scene


func ray() -> Object:
	var query := PhysicsRayQueryParameters3D.create(Vector3(9.25, 1, 3), Vector3(9.25, 1, -3))
	return root.world_3d.direct_space_state.intersect_ray(query).get("collider")


func scenario() -> void:
	var fixtures := FileAccess.get_file_as_string("res://ac123.jsonl")
	var source = JSON.parse_string(fixtures.get_slice("\n", 0))
	if not check(source is Dictionary, "read AC2 doorway fixture"):
		return
	var collider: Dictionary = source
	collider.id = ID
	var holder := Node3D.new()
	root.add_child(holder)
	var client := attach(holder)
	if not initial(client, collider):
		return
	var wall := owned_node(client)
	var local := StandardMaterial3D.new()
	local.resource_name = LOCAL
	local.albedo_color = Color.BLUE
	wall.set_surface_override_material(0, local)
	var notes := Node3D.new()
	notes.name = "ArtistNotes"
	notes.position = Vector3(0, 2, 0)
	wall.add_child(notes)
	notes.owner = holder
	await physics_frame
	await physics_frame
	var body := ray() as StaticBody3D
	if not check(body != null and body.get_parent() == wall, "native collision from the linked doorway"):
		return
	var shape := body.get_child(0) as CollisionShape3D
	var box := shape.shape as BoxShape3D if shape != null else null
	if not check(box != null and box.size.is_equal_approx(Vector3(0.5, 2, 0.25)), "native box dimensions"):
		return
	var marker := Node3D.new()
	marker.name = "ArtistMarker"
	shape.add_child(marker)
	marker.owner = holder
	var bad_collider := collider.duplicate(true)
	bad_collider.seq = "1.5"
	send(client, bad_collider)
	check(ray() == body, "ambiguous collision envelope keeps prior working shapes")
	geometry_updates(client, wall)
	if not revision_controls(client, wall, notes):
		return
	# Use the client drain path to exercise abandonment of a failed staged snapshot.
	begin(client)
	client.stream.feed(frame({"t": "mesh", "id": ID}, PackedByteArray([1, 2, 3])))
	client.stream.feed(frame({"t": "sync_end"}))
	client.peer = StreamPeerTCP.new()
	client._drain()
	check(owned_node(client) == wall and notes.get_parent() == wall and wall.mesh.get_surface_count() == 1,
		"failed snapshot cannot replace the committed wall")
	client = null
	holder = reopen(holder)
	if holder == null:
		return
	client = attach(holder)
	wall = owned_node(client)
	if not check(wall != null and wall.owner == holder and wall.get_meta("blendity_id") == ID,
		"adopt the saved wall by stable owner ID"):
		return
	check(material_at(wall, 0) == "Wall trim" and wall.has_node("ArtistNotes"), "saved resource and direct artist child")
	# This snapshot ends before its mesh worker returns.
	begin(client)
	materials(client)
	send(client, collider)
	if not check(send(client, {"t": "sync_end"}), "reconnect while new mesh is pending"):
		return
	wall = owned_node(client)
	mesh(client, [0, 1], "d")
	var restored: StandardMaterial3D = null
	if wall.get_surface_override_material_count() > 0:
		restored = wall.get_surface_override_material(0) as StandardMaterial3D
	check(restored != null and restored.resource_name == LOCAL and restored.albedo_color == Color.BLUE
		and material_at(wall, 1) == "Wall trim", "late mesh restores the saved override to its original slot")
	var new_notes := wall.get_node_or_null("ArtistNotes") as Node3D
	check(new_notes != null and new_notes.owner == holder and new_notes.position == Vector3(0, 2, 0),
		"reconnect preserves local child and its saved position")
	check(wall.find_child("ArtistMarker", true, false) != null, "reconnect preserves local child inside generated collision")
	await physics_frame
	await physics_frame
	check(ray() != null, "reconnected collision still works")
	send(client, {"t": "delete", "id": ID})
	await physics_frame
	await physics_frame
	check(ray() == null and owned_node(client) == null, "delete retires linked owner and collision")
	check(holder.find_child("ArtistNotes", true, false) != null and holder.find_child("ArtistMarker", true, false) != null,
		"delete retains both unrelated artist edits")
	holder.free()


func run() -> void:
	await scenario()
	print("1208 ", checks, " checks, ", failures, " failures")
	quit(int(failures > 0))


# Two explicit triangles in sender slot order. _VERT IDs are dense across the full mesh,
# while extras.slot persists even when a primitive is absent or reordered.
func glb(order: Array) -> PackedByteArray:
	var binary := PackedByteArray()
	var doc := {"asset": {"version": "2.0"}, "bufferViews": [], "accessors": [],
		"meshes": [{"primitives": []}], "buffers": []}
	for slot in order:
		var x := float(slot * 2)
		var attributes := {
			"POSITION": accessor(doc, binary, "VEC3", 5126, PackedFloat32Array([x, 0, 0, x + 1, 0, 0, x, 1, 0]).to_byte_array()),
			"NORMAL": accessor(doc, binary, "VEC3", 5126, PackedFloat32Array([0, 0, 1, 0, 0, 1, 0, 0, 1]).to_byte_array()),
			"TEXCOORD_0": accessor(doc, binary, "VEC2", 5126, PackedFloat32Array([0, 0, 1, 0, 0, 1]).to_byte_array()),
			"TEXCOORD_1": accessor(doc, binary, "VEC2", 5126, PackedFloat32Array([0.25, 0.25, 0.75, 0.25, 0.25, 0.75]).to_byte_array()),
			"TANGENT": accessor(doc, binary, "VEC4", 5126, PackedFloat32Array([1, 0, 0, -1, 1, 0, 0, -1, 1, 0, 0, -1]).to_byte_array()),
			"_VERT": accessor(doc, binary, "SCALAR", 5125, PackedInt32Array([slot * 3, slot * 3 + 1, slot * 3 + 2]).to_byte_array())}
		var indices := accessor(doc, binary, "SCALAR", 5125, PackedInt32Array([0, 1, 2]).to_byte_array())
		doc.meshes[0].primitives.append({"attributes": attributes, "indices": indices, "extras": {"slot": slot}})
	doc.buffers.append({"byteLength": binary.size()})
	var json := JSON.stringify(doc).to_utf8_buffer()
	while json.size() % 4 != 0:
		json.append(32)
	var result := StreamPeerBuffer.new()
	result.put_u32(0x46546c67)
	result.put_u32(2)
	result.put_u32(28 + json.size() + binary.size())
	result.put_u32(json.size())
	result.put_u32(0x4e4f534a)
	result.put_data(json)
	result.put_u32(binary.size())
	result.put_u32(0x004e4942)
	result.put_data(binary)
	return result.data_array


func accessor(doc: Dictionary, binary: PackedByteArray, kind: String, component: int, data: PackedByteArray) -> int:
	var view: int = doc.bufferViews.size()
	doc.bufferViews.append({"buffer": 0, "byteOffset": binary.size(), "byteLength": data.size()})
	binary.append_array(data)
	doc.accessors.append({"bufferView": view, "componentType": component, "count": 3, "type": kind})
	return view
