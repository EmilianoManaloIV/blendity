# SPDX-License-Identifier: GPL-2.0-or-later
# Only staged with the disposable volume trial.
extends RefCounted

const Runtime = preload("res://addons/blendity_livelink/volumes/runtime.gd")
const SCENE = "godot/wall.tscn"
const PHASES = {
	"wall":["before","reconnected","refreshed"],
	"controls":["mansion","enabled","triggerOff","primitiveOff","meshOff","disabled","disabledReconnect","restored"],
	"effects":["effects","changed"],
	"legacy":["legacy"]
}
var tree
var folder
var kind
var plan
var scene
var generation = 1
var session
var tick = 1
var phase
var peer
var stream
var wire
var port
var offer
var syncing = false
var synced = false
var frames = []
var signals = []
var listeners = []
var alarm
var actions = []
var coverage = []
var listener_id = ""
var listening_since = 0
var windows = []
var window_valid = true
var queries = []
var mixed_box
var failed = false


func setup(host, mode):
	tree = host
	folder = host.d
	kind = "wall" if mode == "offline" else mode
	session = folder.trim_suffix("/")
	if not session.is_absolute_path() or session.get_file() != kind:
		return false
	if mode == "offline":
		generation = 0
		session = "offline"
		tick = 4
		phase = "offline"
		return FileAccess.file_exists(folder+SCENE) and not FileAccess.file_exists(raw_path())
	if DirAccess.make_dir_absolute(folder+"godot") != OK:
		return false
	if kind in ["mixed","freight"]:
		phase = kind
		if kind == "mixed":
			mixed_box = box(tree.root, Vector3(-30,1,0), Vector3(1,2,1))
		return true
	plan = JSON.parse_string(FileAccess.get_file_as_string(folder+"plan.json"))
	if not plan is Dictionary or plan.get("case") != kind or plan.get("phases") != PHASES[kind]:
		return false
	session = plan.get("session")
	return session is String and not session.is_empty()


func raw_path():
	return folder+"godot/%s.raw.json"%tick


func publish(name, value):
	var path = folder+name
	var file = FileAccess.open(path+".tmp", FileAccess.WRITE)
	if not file or FileAccess.file_exists(path):
		return false
	file.store_string(value)
	file.flush()
	var ok = file.get_error() == OK
	file.close()
	return ok and DirAccess.rename_absolute(path+".tmp",path) == OK


func record(topic, data):
	var row = {"engine":"godot","case":kind,"phase":phase,"tick":tick,"session":session,
		"generation":generation,"pid":OS.get_process_id(),"raw":raw_path().trim_prefix(folder),"data":data}
	var path = folder+"godot/"+topic+".jsonl"
	var file = FileAccess.open(path,FileAccess.READ_WRITE if FileAccess.file_exists(path) else FileAccess.WRITE)
	if not file:
		failed = true
		return
	file.seek_end()
	file.store_line(JSON.stringify(row))
	file.flush()
	if file.get_error() != OK:
		failed = true
	file.close()


func watch(link):
	link.child_entered_tree.connect(listen)
	if kind not in ["freight","controls","wall","legacy"]: return
	if kind in ["controls","legacy"]:
		# Project-local action target. Only native callbacks may turn it on.
		alarm = Node3D.new()
		alarm.visible = false
		tree.root.add_child(alarm)
	# Freight has no VG1 until the edit. Use the real component that the
	# applier reuses, without creating any groups or registering any sensors.
	var runtime = Runtime.new()
	runtime.name = "BlendityVolumes"
	link.add_child(runtime)
	runtime.owner = link.owner
	listener_id = str(runtime.get_instance_id())
	if not attached(): failed = true
	listening_since = Time.get_ticks_usec()


func channels():
	return [["group_entered","Enter"],["group_stayed","Stay"],["group_exited","Exit"],["group_cancelled","Cancel"]]


func checkpoint(stage):
	if kind not in ["wall","legacy"]: return
	var ready = attached()
	coverage.append([stage,Time.get_ticks_usec(),ready])
	if not ready: failed = true


func attached():
	if kind in ["controls","legacy"] and (not is_instance_valid(alarm) or not alarm.is_inside_tree()):
		return false
	var runtime = tree.a.root.get_node_or_null("BlendityVolumes")
	if not runtime or runtime.get_script() != Runtime or not runtime.is_inside_tree(): return false
	if listener_id != "" and listener_id != str(runtime.get_instance_id()): return false
	for pair in channels():
		if not runtime.is_connected(pair[0],contact.bind(pair[1])): return false
	return true


func listen(node):
	if node.get_script() != Runtime: return
	# Re-entry rebuilds the runtime membership index. Never repair lost
	# subscriptions mid-window and then present the interval as observed.
	if listener_id != "":
		if not attached(): failed = true
	else:
		for pair in channels():
			var callback = contact.bind(pair[1])
			if not node.is_connected(pair[0],callback) and node.connect(pair[0],callback) != OK:
				failed = true
	listeners.append([Engine.get_physics_frames(),str(node.get_instance_id())])


func begin_trigger(actor):
	if not attached(): window_valid = false
	windows.append({"actor":str(actor.get_instance_id()),"start":signals.size(),
		"fromFrame":Engine.get_physics_frames()})


func end_trigger(group, enabled):
	var window = windows.back()
	window.stop = signals.size()
	window.toFrame = Engine.get_physics_frames()
	window.group = group
	if not attached() or window.toFrame <= window.fromFrame: window_valid = false
	var events = []
	for entry in signals.slice(window.start,window.stop):
		if entry[1] != group or entry[2] != window.actor: window_valid = false
		events.append(entry[3])
	if enabled:
		if events.size() < 2 or events.front() != "Enter" or events.back() != "Exit":
			window_valid = false
		elif events.count("Stay") != events.size()-2:
			window_valid = false
	elif window.stop != window.start:
		window_valid = false


func contact(group,actor,event):
	var id = str(actor.get_instance_id()) if is_instance_valid(actor) else "freed"
	signals.append([Engine.get_physics_frames(),group,id,event])
	if not alarm or group != "200" or event == "Stay": return
	var before = alarm.visible
	alarm.visible = event == "Enter"
	actions.append([signals.size()-1,event,before,alarm.visible])


func received(header):
	frames.append([Time.get_ticks_usec(),header.t])
	if header.t == "sync":
		if syncing: failed = true
		syncing = true
		synced = false
	elif header.t == "sync_end":
		if not syncing: failed = true
		synced = syncing
		syncing = false


func open_generation():
	checkpoint("connect")
	if failed: return false
	var start = Time.get_ticks_msec()
	var name = "port.txt" if generation == 1 else "port2.txt"
	while not tree.read(name):
		if Time.get_ticks_msec()-start > 420000: return false
		await tree.process_frame
	port = tree.read(name)
	stream = tree.Stream.new()
	peer = StreamPeerTCP.new()
	synced = false
	if peer.connect_to_host("127.0.0.1",port) != OK: return false
	while peer.get_status() == StreamPeerTCP.STATUS_CONNECTING:
		if peer.poll() != OK or Time.get_ticks_msec()-start > 420000: return false
		await tree.process_frame
	var hello = tree.Discovery.hello("Godot")
	offer = JSON.parse_string(hello.get_string_from_utf8())
	if kind == "legacy":
		# Discovery emits sorted compact JSON. Parsing and re-encoding converts
		# AC2 integer limits to decimal tokens, which the sender rejects.
		var text = hello.get_string_from_utf8()
		var suffix = ',"vg":1}\n'
		if not text.ends_with(suffix) or not offer.has("ac"): return false
		text = text.trim_suffix(suffix) + "}\n"
		offer.erase("vg")
		if JSON.parse_string(text) != offer: return false
		hello = text.to_utf8_buffer()
	if peer.put_data(hello) != OK: return false
	wire = FileAccess.open(folder+"godot/%s.wire"%generation,FileAccess.WRITE)
	return wire != null and publish("godot/%s.hello"%generation,hello.get_string_from_utf8())


func drain(available):
	var packet = peer.get_data(available)
	if packet[0] != OK: return false
	wire.store_buffer(packet[1])
	stream.feed(packet[1])
	while stream.pending_bytes():
		var pair = stream.next_message()
		if not pair: break
		if pair[0].t == "sync": checkpoint("sync")
		tree.a.apply(pair[0],pair[1])
		if pair[0].t == "sync_end": checkpoint("sync_end")
		received(pair[0])
	tree.a.flush()
	return stream.error.is_empty() and not failed and wire.get_error() == OK


func barrier():
	var start = Time.get_ticks_msec()
	var quiet = start
	while Time.get_ticks_msec()-start < 420000:
		if peer.poll() != OK or peer.get_status() != StreamPeerTCP.STATUS_CONNECTED: return false
		var current = tree.read("tick.txt")
		if current > tick: return false
		if current != tick: quiet = Time.get_ticks_msec()
		var available = peer.get_available_bytes()
		if available < 0: return false
		if available > 0:
			if not drain(available): return false
			quiet = Time.get_ticks_msec()
		# A binary header may consume the last available byte before its payload arrives.
		if current == tick and synced and not stream.pending_bytes() and stream._header.is_empty() and Time.get_ticks_msec()-quiet > 650:
			wire.flush()
			return wire.get_error() == OK and not tree.a.ac.needs_sync
		await tree.process_frame
	return false


func reconnect():
	var start = Time.get_ticks_msec()
	if peer.get_status() != StreamPeerTCP.STATUS_CONNECTED: return false
	while true:
		if Time.get_ticks_msec()-start > 420000: return false
		if peer.poll() != OK: return false
		# FIN can close the socket inside poll. Only a live socket can report trailing bytes.
		var status = peer.get_status()
		if status == StreamPeerTCP.STATUS_NONE: break
		if status != StreamPeerTCP.STATUS_CONNECTED: return false
		if peer.get_available_bytes() != 0: return false
		await tree.process_frame
	wire.close()
	frames.append([Time.get_ticks_usec(),"EOF"])
	if not publish("godot.closed",session): return false
	generation = 2
	session = plan.get("reconnectedSession")
	if not session is String or session.is_empty() or session == plan.session: return false
	return await open_generation()


func execute():
	if generation == 0:
		return await reopen()
	scene = Node3D.new()
	tree.root.add_child(scene)
	tree.a = tree.Applier.new(scene,scene)
	watch(tree.a.root)
	if not await open_generation(): return false
	for label in plan.phases:
		phase = label
		if label in ["disabledReconnect","reconnected"] and not await reconnect(): return false
		if not await barrier(): return false
		if not await observe(): return false
		if not publish("godot-%s.ok"%tick,session): return false
		tick += 1
	wire.close()
	var start = Time.get_ticks_msec()
	while not FileAccess.file_exists(folder+"done.txt"):
		if Time.get_ticks_msec()-start > 420000: return false
		await tree.process_frame
	return true


func box(parent, center, size):
	var body = StaticBody3D.new()
	var cs = CollisionShape3D.new()
	cs.shape = BoxShape3D.new()
	cs.shape.size = size
	cs.position = center
	parent.add_child(body)
	body.add_child(cs)
	if scene:
		body.owner = scene
		cs.owner = scene
	cs.set_meta("manual_id",Crypto.new().generate_random_bytes(16).hex_encode())
	return cs


func transform_rows(t):
	return [[t.origin.x,t.origin.y,t.origin.z],
		str(t.basis.x),str(t.basis.y),str(t.basis.z)]


func inventory():
	var rows = []
	for cs in scene.find_children("*","CollisionShape3D",true,false):
		var body = cs.get_parent()
		if not body is CollisionObject3D: continue
		var obj = body.get_parent()
		rows.append({"path":str(cs.get_path()),"owner":str(obj.get_meta("blendity_id","")),
			"owned":cs.owner == scene and body.owner == scene and obj.owner == scene,
			"part":cs.get_meta("blendity_collider_id",""),"manual":cs.get_meta("manual_id",""),
			"generated":body.get_meta("blendity_generated",false),"area":body is Area3D,
			"managed":cs.has_meta("blendity_collider_id") or body.has_meta("blendity_part"),
			"members":cs.get_meta("blendity_volume_members",{}),"layer":body.collision_layer,
			"mask":body.collision_mask,"disabled":cs.disabled,"local":transform_rows(cs.transform),
			"body":transform_rows(body.transform),"object":transform_rows(obj.transform),
			"shape":cs.shape.get_class() if cs.shape else "",
			"size":str(cs.shape.size) if cs.shape is BoxShape3D else ""})
	return rows


func wall(rows):
	var data = {"parts":[]}
	var manuals = []
	for row in rows:
		if row.owner != "10" or not row.owned or row.disabled or row.area or row.shape != "BoxShape3D":
			continue
		var x = row.local[0][0]*1000.0
		if row.manual:
			manuals.append(row)
		elif row.generated and row.part:
			data.parts.append(row.part)
			if row.part == "1": data.firstXmm = -x
	data.parts.sort_custom(func(left,right): return int(left)<int(right))
	if manuals.size() == 1:
		data.manualId = manuals[0].manual
		data.manualCenterMm = manuals[0].local[0][0]*1000.0
		data.manualManaged = manuals[0].managed
	if generation == 0:
		data.networkConnected = peer != null
	if tick >= 3:
		data.savedPath = SCENE
		data.savedSha256 = FileAccess.get_sha256(folder+SCENE)
	record("wall",data)
	if manuals.size() != 1 or data.parts.size() != 66 or not data.has("firstXmm"):
		record("gaps",{"reason":"Incomplete owned wall inventory"})


func reopen():
	var packed = ResourceLoader.load(folder+SCENE,"PackedScene",ResourceLoader.CACHE_MODE_IGNORE)
	if not packed is PackedScene: return false
	scene = packed.instantiate()
	if not scene: return false
	# Inspect the actual packed component before tree entry. Do not repair it.
	var runtime = scene.get_node_or_null("Blendity Live Link/BlendityVolumes")
	if not runtime or runtime.get_script() != Runtime or runtime.owner != scene: return false
	tree.root.add_child(scene)
	await settle()
	var rows = inventory()
	wall(rows)
	return finish({"shapes":rows,"sha256":FileAccess.get_sha256(folder+SCENE),"runtimePath":str(scene.get_path_to(runtime))})


func settle():
	for i in 6: await tree.physics_frame


func ray(x, areas, owner, expected):
	var start = Vector3(x,4,0)
	var end = Vector3(x,-2,0)
	var params = PhysicsRayQueryParameters3D.create(start,end)
	params.collide_with_areas = areas
	params.collide_with_bodies = not areas
	params.hit_back_faces = true
	var hit = tree.root.world_3d.direct_space_state.intersect_ray(params)
	var sample = {"from":str(start),"to":str(end),"areas":areas,"hit":not hit.is_empty()}
	queries.append(sample)
	if hit.is_empty(): return false
	var body = hit.collider
	var cs = body.shape_owner_get_owner(body.shape_find_owner(hit.shape))
	sample.path = str(cs.get_path())
	sample.position = str(hit.position)
	sample.owner = str(body.get_parent().get_meta("blendity_id",""))
	sample.shape = cs.shape.get_class()
	sample.part = cs.get_meta("blendity_collider_id","")
	if owner == "mixed": return cs == mixed_box
	if sample.owner != owner or sample.shape != expected or (body is Area3D) != areas:
		record("gaps",{"reason":"Unexpected foreground hit at "+str(start)})
		return false
	return not areas or sample.part == "1"


func actor_at_rest():
	var actor = CharacterBody3D.new()
	var shape = CollisionShape3D.new()
	shape.shape = SphereShape3D.new()
	shape.shape.radius = .05
	actor.add_child(shape)
	actor.position = Vector3(0,50,0)
	tree.root.add_child(actor)
	return actor


func move_actor(actor,point):
	actor.position = point
	await settle()
	queries.append({"frame":Engine.get_physics_frames(),"actor":str(actor.get_instance_id()),
		"position":str(actor.global_position)})


func toggles():
	record("toggles",{"trigger":ray(0,true,"20","BoxShape3D"),
		"primitive":ray(-5,false,"21","BoxShape3D"),"mesh":ray(-10,false,"22","ConcavePolygonShape3D")})
	var actor = actor_at_rest()
	begin_trigger(actor)
	for x in [0,-5,-10]:
		for z in range(-3,4):
			await move_actor(actor,Vector3(x,1,z))
		if x == 0:
			end_trigger("200",phase in ["enabled","primitiveOff","meshOff","restored"])
	actor.free()
	await settle()


func finish(raw):
	raw.frames = frames
	raw.coverage = coverage
	raw.actions = actions
	if alarm:
		raw.alarmId = str(alarm.get_instance_id())
		raw.alarmVisible = alarm.visible
	raw.signals = signals
	raw.listeners = listeners
	raw.listenerId = listener_id
	raw.listeningSinceUsec = listening_since
	raw.triggerWindows = windows
	raw.queries = queries
	raw.phase = phase
	raw.generation = generation
	raw.pid = OS.get_process_id()
	var ok = publish(raw_path().trim_prefix(folder),JSON.stringify(raw))
	frames.clear()
	coverage.clear()
	actions.clear()
	signals.clear()
	windows.clear()
	window_valid = true
	queries.clear()
	return ok and not failed


func callbacks(boundary):
	var kinds = signals.map(func(entry): return entry[3])
	if kind == "freight" and tick == 2:
		if windows.size() != 48 or windows[0].start != 0 or windows[-1].stop != boundary:
			window_valid = false
	if kind == "controls" and tick >= 2:
		if windows.size() != 1 or windows[0].start != boundary or windows[0].stop != signals.size():
			window_valid = false
		var enabled = phase in ["enabled","primitiveOff","meshOff","restored"]
		if enabled and actions != [[boundary,"Enter",false,true],[signals.size()-1,"Exit",true,false]]:
			window_valid = false
		if not enabled and not actions.is_empty(): window_valid = false
	if kind in ["wall","legacy"] and not signals.is_empty():
		record("gaps",{"reason":"Unexpected callback in group-free trial"})
	var observed = attached() and not failed and window_valid
	var window = kinds.slice(boundary)
	var data = {"observed":observed,"events":window,"boundary":boundary}
	if phase == "restored":
		data.stays = window.count("Stay")
		data.events = window.filter(func(event): return event != "Stay")
	if synced and (tick == 1 or phase in ["disabledReconnect","reconnected"]):
		data.syncObserved = data.observed
		data.syncEvents = kinds.slice(0,boundary)
	record("events",data)
	if not data.observed: record("gaps",{"reason":"Missing runtime listener or invalid trigger window"})


func baseline_hello(connected_port, hello):
	port = connected_port
	var text = hello.get_string_from_utf8()
	offer = JSON.parse_string(text)
	if port < 1 or port > 65535 or not offer is Dictionary or offer.get("vg") != 1:
		return false
	return text.to_utf8_buffer() == hello and publish("godot/1.hello",text)


func record_session():
	var caps = offer.caps.duplicate()
	if offer.get("vg") == 1: caps.append("vg124")
	record("sessions",{"port":port,"capabilities":caps,"syncEnd":synced})


func baseline(number):
	tick = number
	if not synced or not offer or failed: return false
	if tick == 1: record_session()
	if kind == "mixed":
		await settle()
		record("mixed",{"independentSolid":ray(-30,false,"mixed","BoxShape3D")})
	if kind == "freight" and tick == 2:
		var boundary = signals.size()
		var actor = actor_at_rest()
		# Walk through the native Transfer gate 1 opening and the untagged sensor.
		var gate = tree.a.objects.get(11)
		if not gate or not gate.is_inside_tree(): return false
		var solids = []
		for body in gate.get_children():
			if body is StaticBody3D:
				for shape in body.get_children():
					if shape is CollisionShape3D and shape.shape and not shape.disabled:
						solids.append([shape.get_meta("blendity_collider_id",""),
							shape.get_meta("blendity_volume_members",{}),str(shape.global_position)])
		if solids.is_empty(): return false
		queries.append({"gate":str(gate.get_path()),"solids":solids})
		for i in range(-8,9):
			await move_actor(actor,gate.to_global(Vector3(0,1,i*.25)))
		var previous = queries.size()
		if not tree.a.objects.has(9001): return false
		for area in tree.a.objects[9001].get_children():
			if not area is Area3D: continue
			for cs in area.get_children():
				if cs.get_meta("blendity_collider_id","") != "2": continue
				if not cs is CollisionShape3D or cs.disabled or not cs.shape: return false
				if not cs.get_meta("blendity_volume_members",{}).is_empty(): return false
				await move_actor(actor,cs.global_position+Vector3.UP*5)
				await move_actor(actor,cs.global_position)
				var overlap = area.overlaps_body(actor)
				queries.append({"untagged":str(cs.get_path()),"overlap":overlap})
				if not overlap: window_valid = false
				await move_actor(actor,cs.global_position+Vector3.UP*5)
		actor.free()
		if queries.size() == previous: return false
		await settle()
		callbacks(boundary)
	else:
		callbacks(signals.size() if tick == 1 else 0)
	return finish({"snapshot":tree.snapshot(),"offer":offer,"port":port})


func legacy_crossing():
	# Same owner and physical trigger as controls, but no VG1 membership.
	var owner = tree.a.objects.get(20)
	if not owner: return false
	var sensor
	for area in owner.get_children():
		if not area is Area3D: continue
		for cs in area.get_children():
			if cs.get_meta("blendity_collider_id","") != "1": continue
			if sensor or not cs is CollisionShape3D or cs.disabled or not cs.shape: return false
			if not cs.get_meta("blendity_volume_members",{}).is_empty(): return false
			sensor = area
	if not sensor: return false
	var actor = actor_at_rest()
	var overlaps = []
	for z in [-3,0,3]:
		await move_actor(actor,Vector3(0,1,z))
		overlaps.append(sensor.overlaps_body(actor))
	queries.append({"sensor":str(sensor.get_path()),"overlaps":overlaps})
	actor.free()
	await settle()
	return overlaps == [false,true,false] and attached()


func observe():
	if kind == "wall" and tick == 1:
		if not tree.a.objects.has(10): return false
		box(tree.a.objects[10],Vector3(.125,0,0),Vector3(.1,.1,.1))
	# Runtime indexes sensor memberships on tree entry, as in baseline playback.
	var link = tree.a.root
	tree.root.remove_child(scene)
	tree.root.add_child(scene)
	await settle()
	var boundary = signals.size()
	var rows = inventory()
	var groups = link.get_meta("blendity_volume_groups",{})
	if kind in ["legacy","wall"]:
		checkpoint("settled")
		if not groups.is_empty() or frames.any(func(entry): return entry[1] == "vg1"):
			window_valid = false
			record("gaps",{"reason":"Unexpected volume group in group-free trial"})
	record_session()
	match phase:
		"mansion":
			var profiles = []
			for id in groups:
				for profile in groups[id].profiles: profiles.append([id,profile])
			record("mansion",{"profiles":profiles})
			record("gaps",{"reason":"No applied member label channel or installed cell scope ledger"})
		"legacy":
			if await legacy_crossing():
				record("legacy",{"traffic":not tree.a.objects.is_empty(),"actions":actions})
			else:
				window_valid = false
				record("gaps",{"reason":"Unverified legacy trigger crossing or alarm connection"})
		"before","reconnected","refreshed":
			if tick == 3:
				var packed = PackedScene.new()
				if packed.pack(scene) != OK or ResourceSaver.save(packed,folder+SCENE) != OK: return false
			wall(rows)
		"effects","changed":
			await effects(link.get_node_or_null("BlendityVolumes"))
		_:
			await toggles()
	callbacks(boundary)
	return finish({"shapes":rows,"groups":groups,"offer":offer,"port":port})


# Trusted local fixtures only. Never derive a binding from a received effect.
func binding(id, purpose, key, fields):
	var resource = preload("res://addons/blendity_livelink/volumes/binding.gd").new()
	resource.group_id = "102" if id == "46" else "100"
	resource.profile_id = id
	resource.key = key
	resource.purpose = purpose
	for field in fields:
		var value = fields[field]
		var type = "bool" if value is bool else ("string" if value is String else "number")
		resource.fields[field] = {"type":type,"value":value}
	return resource


func camera_samples(runtime,actor,resource,points):
	var camera = Camera3D.new()
	var original = Environment.new()
	camera.environment = original
	actor.add_child(camera)
	var token = runtime.bind_local(actor,resource,camera)
	var samples = []
	for i in points.size():
		if i == points.size()-2: resource.enabled = false
		if points.size() > 1 and i == points.size()-1: runtime.unbind_local(token)
		await move_actor(actor,points[i])
		var env = camera.environment
		var active = runtime._local.get(token)
		var label = "unknown"
		if env == original:
			label = "local"
		elif active and active._active and active._applied == env:
			label = resource.key
		samples.append(label)
		queries.append({"key":resource.key,"token":token,"registered":active != null,
			"enabled":resource.enabled,"resource":str(env.get_instance_id()),"output":label,
			"exposure":env.tonemap_exposure,"fog":env.fog_enabled,"density":env.fog_density,
			"tint":str(env.fog_light_color),"masterDb":AudioServer.get_bus_volume_db(0)})
	runtime.unbind_local(token)
	camera.free()
	return samples


func routes(runtime,actor,points):
	var region = NavigationRegion3D.new()
	var mesh = NavigationMesh.new()
	mesh.vertices = PackedVector3Array([Vector3(-4,0,-1),Vector3(-4,0,1),Vector3(4,0,1),Vector3(4,0,-1)])
	mesh.add_polygon(PackedInt32Array([0,1,2,3]))
	region.navigation_mesh = mesh
	tree.root.add_child(region)
	var resource = binding("45","navigation","blocked",{"area":"","cost":1.0,"exclude":true})
	var token = runtime.bind_local(actor,resource,region)
	var map = region.get_world_3d().navigation_map
	var samples = []
	for i in points.size():
		if i == 2: resource.enabled = false
		if i == 3: runtime.unbind_local(token)
		await move_actor(actor,points[i])
		var path = NavigationServer3D.map_get_path(map,Vector3.LEFT*3,Vector3.RIGHT*3,true)
		var iteration = NavigationServer3D.map_get_iteration_id(map)
		queries.append({"token":token,"iteration":iteration,"enabled":region.enabled,
			"cost":region.travel_cost,"path":str(path)})
		if not iteration or not token:
			samples.append("unknown")
		elif path.is_empty():
			samples.append("blocked")
		elif path[0].distance_to(Vector3.LEFT*3)<.01 and path[-1].distance_to(Vector3.RIGHT*3)<.01:
			samples.append("open")
		else:
			samples.append("partial")
	region.free()
	return samples


func effects(runtime):
	if not runtime:
		record("gaps",{"reason":"No installed effects runtime"})
		return
	var actor = actor_at_rest()
	var inside = Vector3.UP
	var outside = Vector3.UP*10
	var points = [outside,inside,inside,inside]
	var hall = binding("42","post_processing","hall",{"exposure":2.0,"smooth":false,
		"tint_r":1.0,"tint_g":1.0,"tint_b":1.0,"contrast":1.0,"saturation":1.0,"bloom":0.0,"vignette":0.0})
	hall.environment = Environment.new()
	hall.environment.tonemap_exposure = 2.0
	var data = {"camera":await camera_samples(runtime,actor,hall,points if tick == 1 else [inside])}
	if tick == 1:
		var rain = binding("44","environment","rain",{"fog_density":.1,"fog_r":1.0,"fog_g":1.0,"fog_b":1.0,"light":1.0})
		rain.environment = Environment.new()
		rain.environment.fog_enabled = true
		rain.environment.fog_density = .1
		data.weather = await camera_samples(runtime,actor,rain,points)
		data.navigation = await routes(runtime,actor,points)
		var pool = binding("46","water","pool",{"surface":2.0,"camera":true,"body":true})
		pool.environment = Environment.new()
		pool.environment.fog_enabled = true
		pool.environment.fog_light_color = Color.BLUE
		var second = Vector3(-13,1,0)
		await camera_samples(runtime,actor,pool,[outside,Vector3(-10,1,0),Vector3(-11.5,1,0),
			second,inside,second,second,second])
		record("gaps",{"reason":"Pool camera and Master levels sampled, no water audio binding"})
	record("effects",data)
	actor.free()
	await settle()
