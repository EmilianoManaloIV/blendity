# SPDX-License-Identifier: GPL-2.0-or-later
# Replay the six AC2 wire examples from 0935 through the live message reader.
extends SceneTree

const Applier := preload("res://addons/blendity_livelink/link_applier.gd")
const Stream := preload("res://addons/blendity_livelink/link_stream.gd")
const Discovery := preload("res://addons/blendity_livelink/link_discovery.gd")
var failures := 0
var packets := []
var link: Applier


func _initialize() -> void:
	run.call_deferred()


func check(ok: bool, label: String) -> void:
	print(("PASS " if ok else "FAIL ") + label)
	if not ok:
		failures += 1


func ray(point: Vector3, bits := 4294967295, area := false):
	var query := PhysicsRayQueryParameters3D.create(point + Vector3.BACK * 3, point + Vector3.FORWARD * 3, bits)
	query.collide_with_bodies = not area
	query.collide_with_areas = area
	return root.world_3d.direct_space_state.intersect_ray(query).get("collider")


func send(index: int) -> void:
	link.apply(packets[index - 1], PackedByteArray())


func run() -> void:
	var hello := Discovery.hello("Godot")
	check(hello.size() <= 512 and JSON.parse_string(hello.get_string_from_utf8()).ac.versions[0] == 2, "offer")
	var stream := Stream.new()
	stream.feed(FileAccess.get_file_as_bytes("res://ac123.jsonl"))
	while stream.pending_bytes():
		packets.append(stream.next_message()[0])
	check(JSON.parse_string(hello.get_string_from_utf8()).ac.parts == 65535, "full part offer")
	var stone := PhysicsMaterial.new()
	stone.friction = 0.7
	var previous = ProjectSettings.get_setting("blendity/physics_materials", null)
	ProjectSettings.set_setting("blendity/physics_materials", {"stone":stone})
	link = Applier.new(root)
	ProjectSettings.set_setting("blendity/physics_materials", previous)
	var obj := {"t":"object", "id":868, "kind":"mesh"}
	link.apply(obj, PackedByteArray())
	var n: Node3D = link.objects[868]
	send(1)
	await physics_frame
	await physics_frame
	var jamb = ray(Vector3(0.6,1,0))
	check(jamb is StaticBody3D and jamb.get_child_count() == 2 and not ray(Vector3.UP), "doorway")
	if not jamb:
		quit(1)
		return
	var large: Dictionary = packets[0].duplicate(true)
	large.id = 869
	large.parts.clear()
	for i in 156:
		var box: Dictionary = packets[0].parts[0].duplicate(true)
		box.part = str(i + 1)
		box.center = [100 + i, 1, 0]
		large.parts.append(box)
	link.apply({"t":"object", "id":869, "kind":"mesh"}, PackedByteArray())
	stream.feed((JSON.stringify(large) + "\n").to_utf8_buffer())
	link.apply(stream.next_message()[0], PackedByteArray())
	await physics_frame
	var big = ray(Vector3(255,1,0))
	check(big is StaticBody3D and big.get_child_count() == 156, "last of 156 boxes collides")
	link.apply({"t":"colliderSet","v":2,"id":869,"seq":"2","op":"remove"}, PackedByteArray())
	await physics_frame
	check(not ray(Vector3(255,1,0)), "large set retired")
	var manual := Node3D.new()
	jamb.add_child(manual)
	send(1)
	check(is_instance_valid(jamb) and jamb.get_child_count() == 3, "idempotent replay")
	send(2)
	send(1)
	await physics_frame
	check(not ray(Vector3(0.6,1,0)) and ray(Vector3(1,1,0)) != null, "wider door and old replay")
	link.apply({"t":"transform","id":868,"position":[10,0,0],"rotation":[0,1,0,0],"scale":[2,2,2]}, PackedByteArray())
	send(3)
	await physics_frame
	var sphere = ray(Vector3(12,4,-6),2)
	check(sphere is StaticBody3D and sphere.physics_material_override == stone and sphere.collision_mask == 4, "transformed stone")
	check(not ray(Vector3(12,4,-6),1), "layer exclusion")
	var area = ray(Vector3(6,2,0),4,true)
	check(area is Area3D and area.collision_mask == 2 and not ray(Vector3(6,2,0)), "trigger only")
	check(area is Area3D and area.get_child(0).shape is CapsuleShape3D and area.get_child(0).basis.y.is_equal_approx(Vector3.BACK), "capsule axis")
	var inside := Vector3(10.3,0.3,-0.3)
	check(ray(inside) is StaticBody3D, "convex interior")
	send(4)
	await physics_frame
	check(not ray(inside) and not ray(Vector3(6,2,0),4,true), "unavailable retires solids and areas")
	send(5)
	await physics_frame
	check(ray(inside) is StaticBody3D, "hull restored")
	send(6)
	send(5)
	await physics_frame
	check(not ray(inside) and is_instance_valid(manual), "tombstone retains manual child")
	link.apply({"t":"sync"}, PackedByteArray())
	send(1)
	await physics_frame
	check(ray(Vector3(11.5,2,0)) is StaticBody3D, "fresh sequence")
	link.ac.materials.clear()
	send(3)
	await physics_frame
	check(not ray(Vector3(11.5,2,0)) and not ray(inside), "missing material rejects whole replacement")
	send(5)
	link.apply({"t":"transform","id":868,"scale":[2,1,1]}, PackedByteArray())
	await physics_frame
	check(not ray(Vector3(-0.2,0.2,0)), "scale delta retires invalid collision")
	stream.feed('{"t":"colliderSet","id":868,"id":9}\n'.to_utf8_buffer())
	check(not stream.next_message()[0].has("id"), "ambiguous owner rejected")
	link.apply({"t":"transform","id":868}, PackedByteArray())
	var muted: Dictionary = packets[0].duplicate(true)
	muted.seq = "7"
	muted.parts[0].mask = 0
	link.apply(muted, PackedByteArray())
	await physics_frame
	check(not ray(Vector3(-0.75,1,0)) and ray(Vector3(0.75,1,0)) != null, "zero mask excludes queries")
	await check_mixed_children()
	await check_owner_tokens()
	await check_collision_choices()
	print("AC2 failures ", failures)
	quit(int(failures > 0))


func check_collision_choices() -> void:
	var empty := PackedByteArray()
	var obj := {"t":"object", "id":871, "kind":"mesh", "position":[50,0,0]}
	link.apply({"t":"sync"}, empty)
	link.apply(obj, empty)
	var mixed: Dictionary = packets[0].duplicate(true)
	mixed.id = 871
	mixed.parts[1].trigger = true
	link.apply(mixed, empty)
	await physics_frame
	var solid := Vector3(49.25, 1, 0)
	var volume := Vector3(50.75, 1, 0)
	check(ray(solid) is StaticBody3D and ray(volume, 1, true) is Area3D, "mixed choices")
	var partial := mixed.duplicate(true)
	partial.seq = "2"
	partial.parts = [mixed.parts[1]]
	link.apply(partial, empty)
	await physics_frame
	check(not ray(solid) and ray(volume, 1, true) is Area3D and not ray(volume), "only trigger remains")
	partial.seq = "3"
	partial.parts = [mixed.parts[0]]
	link.apply(partial, empty)
	await physics_frame
	check(ray(solid) is StaticBody3D and not ray(volume, 1, true), "only solid remains")
	link.apply({"t":"colliderSet", "v":2, "id":871, "seq":"4", "op":"remove"}, empty)
	link.apply(mixed, empty)
	await physics_frame
	check(not ray(solid) and not ray(volume, 1, true), "disable both and ignore older set")
	mixed.seq = "5"
	link.apply(mixed, empty)
	await physics_frame
	check(ray(solid) is StaticBody3D and ray(volume, 1, true) is Area3D, "re-enable both")
	obj.hasCollider = false
	link.apply(obj, empty)
	await physics_frame
	check(not ray(solid) and not ray(volume, 1, true), "owner disables both roles")
	link.apply({"t":"collider","id":871,"shape":"box","center":[0,0,0],"size":[1,1,1]}, empty)
	await physics_frame
	var center := Vector3(50, 0, 0)
	check(ray(center) is StaticBody3D, "single box before reconnect")
	link.apply({"t":"sync"}, empty)
	link.apply(obj, empty)
	link.apply({"t":"sync_end"}, empty)
	await physics_frame
	check(not ray(center), "reconnect with single box disabled")
	mixed.seq = "1"
	link.apply(mixed, empty)
	await physics_frame
	check(ray(solid) is StaticBody3D and ray(volume, 1, true) is Area3D, "reconnect accepts fresh choices")


func check_mixed_children() -> void:
	var empty := PackedByteArray()
	var light := {"t":"light", "id":869}
	var packet: Dictionary = packets[0].duplicate(true)
	packet.id = 869
	link.apply({"t":"object","id":869,"position":[20,0,0]}, empty)
	link.apply(light, empty)
	var lamp: Node = link.objects[869].get_child(0)
	link.apply(packet, empty)
	await physics_frame
	var point := Vector3(20.75,1,0)
	check(ray(point) is StaticBody3D, "collision alongside light")
	link.apply({"t":"colliderSet","v":2,"id":869,"seq":"2","op":"remove"}, empty)
	await physics_frame
	check(not ray(point) and is_instance_valid(lamp), "retire collision past light marker")

	# A facing child can also arrive after the generated body.
	link.apply({"t":"object","id":870,"position":[30,0,0]}, empty)
	packet.id = 870
	light.id = 870
	link.apply(packet, empty)
	link.apply(light, empty)
	await physics_frame
	check(ray(Vector3(30.75,1,0)) is StaticBody3D, "light creation preserves collision")


func check_owner_tokens() -> void:
	var stream := Stream.new()
	var empty := PackedByteArray()
	var point := Vector3(40.75,1,0)
	for token in ["868.0", "868.000000000000000001", "9007199254740990.5", "868e0"]:
		var id := 9007199254740990 if token == "9007199254740990.5" else 868
		var obj := {"t":"object","id":id,"kind":"mesh","position":[40,0,0]}
		var packet: Dictionary = packets[0].duplicate(true)
		packet.id = id
		link.apply({"t":"sync"}, empty)
		link.apply(obj, empty)
		link.apply(packet, empty)
		link.apply({"t":"sync_end"}, empty)
		await physics_frame
		var body = ray(point)
		var removal := '{"seq":"9","op":"remove","t":"colliderSet","v":2,"id" : %s }\n'
		stream.feed((removal % token).to_utf8_buffer())
		link.apply(stream.next_message()[0], empty)
		await physics_frame
		check(link.ac.needs_sync and link.ac.latest[id].seq == "1" and is_instance_valid(body) and ray(point) == body,
			"invalid owner preserves collision and sequence " + token)
		link.apply({"t":"sync"}, empty)
		link.apply(obj, empty)
		link.apply(packet, empty)
		link.apply({"t":"sync_end"}, empty)
		stream.feed((removal % str(id)).to_utf8_buffer())
		link.apply(stream.next_message()[0], empty)
		await physics_frame
		check(not link.ac.needs_sync and link.ac.latest[id].seq == "9" and not ray(point), "integer owner after resync")
	stream.feed('{"id":9007199254740991,"t":"colliderSet","op":"remove","v":2,"seq":"1"}\n'.to_utf8_buffer())
	check(stream.next_message()[0].get("id") == 9007199254740991, "maximum owner first")
	stream.feed('{"id":868.0,"parts":[{"id":868}],"t":"colliderSet"}\n'.to_utf8_buffer())
	check(not stream.next_message()[0].has("id"), "nested id cannot validate fractional owner")
