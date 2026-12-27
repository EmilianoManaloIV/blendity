# SPDX-License-Identifier: GPL-2.0-or-later
extends SceneTree
const Applier = preload("res://addons/blendity_livelink/link_applier.gd")
const Stream = preload("res://addons/blendity_livelink/link_stream.gd")
const Discovery = preload("res://addons/blendity_livelink/link_discovery.gd")
var d = OS.get_environment("VG_RUN").replace("\\","/")+"/"
var a
func read(f):
	return int(FileAccess.get_file_as_string(d+f)) if FileAccess.file_exists(d+f) else 0
func save(f,j):
	var out = FileAccess.open(d+f, FileAccess.WRITE)
	out.store_string(JSON.stringify(j))
	out.close()
func snapshot():
	var ret = {"groups":a.root.get_meta("blendity_volume_groups",{}).keys(),"parts":[],"meshes":[],"members":[]}
	for id in a.objects:
		for body in a.objects[id].get_children():
			if not body is CollisionObject3D: continue
			for c in body.get_children():
				if not c is CollisionShape3D or c.disabled or not c.shape: continue
				if c.shape is ConcavePolygonShape3D: ret.meshes.append(str(id))
				var part = c.get_meta("blendity_collider_id","")
				if part!="": ret.parts.append([str(id),part,body is Area3D])
				var mm = c.get_meta("blendity_volume_members",{})
				for group in mm:
					for m in mm[group]:
						ret.members.append([group,str(id),m if part=="" else part])
	for key in ret: ret[key].sort()
	return ret
func _initialize():
	run.call_deferred()
var extra
func run():
	var mode=OS.get_environment("VG_CASE")
	var offline=OS.get_environment("VG_OFFLINE")=="1"
	if offline or mode in ["offline","controls","effects","wall","legacy"] or (OS.get_environment("VG_SUPPLEMENT")=="1" and mode in ["mixed","freight"]):
		if OS.get_environment("VG_SUPPLEMENT")!="1" or offline!=(mode=="offline"):
			quit(6)
			return
		extra=load("res://godot_volume.gd").new()
		if not extra.setup(self,mode):
			quit(7)
			return
		if mode not in ["mixed","freight"]:
			quit(0 if await extra.execute() else 8)
			return
	var start = Time.get_ticks_msec()
	while not read("port.txt"):
		if Time.get_ticks_msec()-start>240000: quit(1); return
		await process_frame
	a=Applier.new(root)
	if extra:extra.watch(a.root)
	var stream=Stream.new()
	var peer=StreamPeerTCP.new()
	if peer.connect_to_host("127.0.0.1",read("port.txt"))!=OK: quit(2);return
	while peer.get_status()==StreamPeerTCP.STATUS_CONNECTING:
		peer.poll()
		await process_frame
	var hello=Discovery.hello("Godot")
	if peer.put_data(hello)!=OK:quit(3);return
	if extra and not extra.baseline_hello(peer.get_connected_port(),hello):
		quit(11)
		return
	var tick=0
	var sample=0
	var count=0
	var quiet=Time.get_ticks_msec()
	var out=FileAccess.open(d+"godot.wire",FileAccess.WRITE)
	while not FileAccess.file_exists(d+"done.txt"):
		peer.poll()
		if Time.get_ticks_msec()-start>720000:quit(4);return
		if peer.get_status()!=StreamPeerTCP.STATUS_CONNECTED:
			await create_timer(.25).timeout
			if FileAccess.file_exists(d+"done.txt"):break
			quit(5);return
		var t=read("tick.txt")
		if t>tick:
			tick=t
			quiet=Time.get_ticks_msec()
		if peer.get_available_bytes():
			var bytes=peer.get_data(peer.get_available_bytes())[1]
			out.store_buffer(bytes)
			stream.feed(bytes)
			while stream.pending_bytes():
				var pair=stream.next_message()
				if not pair:break
				a.apply(pair[0],pair[1])
				if extra:extra.received(pair[0])
				if pair[0].t=="vg1" and a.root.has_node("BlendityVolumes"):
					bind_events(a.root.get_node("BlendityVolumes"))
				count+=1
			quiet=Time.get_ticks_msec()
		if extra and (extra.failed or not stream.error.is_empty()):
			quit(10)
			return
		var complete=not extra or (extra.synced and stream._header.is_empty())
		if tick>sample and count and complete and not stream.pending_bytes() and Time.get_ticks_msec()-quiet>650:
			var state=snapshot()
			state.syncEvents=events.duplicate(true)
			state.actions=actions.duplicate(true)
			state.tick=tick
			print("TICK ",tick," count ",count," groups ",state.groups," members ",state.members," parts ",state.parts.size())
			if OS.get_environment("VG_CASE")=="mansion": await playback(state)
			if OS.get_environment("VG_CASE")=="northlight" and a.objects.has(134) and tick==1:
				rays(state)
				traverse(state)
			var kind=OS.get_environment("VG_CASE")
			if tick==2 and kind in ["northlight","freight","festival"]: await crossing(state,kind)
			state.actions=actions.duplicate(true)
			state.worldEvents=world_events.duplicate(true)
			save("godot-%s.json"%tick,state)
			if extra and not await extra.baseline(tick):
				quit(9)
				return
			save("godot-%s.ok"%tick,true)
			sample=tick
		await process_frame
	out.close()
	quit()
var actions=[]
var action_bindings={}
func bind_events(runtime):
	for pair in [["group_entered","Enter"],["group_exited","Exit"],["group_cancelled","Cancel"]]:
		var cb=record_event.bind(pair[1])
		if not runtime.is_connected(pair[0],cb):runtime.connect(pair[0],cb)
var world_events=[]
var events=[]
var step=-1
func record_event(group,actor,kind):
	if not is_instance_valid(actor) or not actor.has_meta("actor_id"):
		var body_type=actor.get_class() if is_instance_valid(actor) else "freed"
		var path=str(actor.get_path()) if is_instance_valid(actor) and actor.is_inside_tree() else "(detached)"
		world_events.append([step,path,body_type,group,kind])
		print("OTHER CONTACT ",world_events.back())
		return
	events.append([step,actor.get_meta("actor_id"),group,kind])
	for e in a.volumes.groups.get(group,{}).get("effects",[]):
		if e.purpose=="trigger" and action_bindings.has(e.key): actions.append([step,group,kind,e.key])
func playback(state):
	var runtime = a.root.get_node("BlendityVolumes")
	bind_events(runtime)
	root.remove_child(a.root)
	root.add_child(a.root)
	await physics_frame
	var actor=CharacterBody3D.new()
	var spec=JSON.parse_string(FileAccess.get_file_as_string(OS.get_environment("VG_MANSION"))).actors[0]
	actor.set_meta("actor_id",spec.id)
	var shape=CollisionShape3D.new()
	shape.shape=SphereShape3D.new()
	shape.shape.radius=.01
	actor.add_child(shape)
	actor.position=Vector3(1000,1000,1000)
	root.add_child(actor)
	var samples={}
	for id in runtime._groups: samples[id]=[]
	for pos in spec.path:
		step+=1
		actor.position=Vector3(-pos[0],pos[1],pos[2])
		for frame in 5: await physics_frame
		for id in samples:
			var g=runtime._groups[id]
			var occupied=runtime._occupied.has([id,actor.get_instance_id()])
			var value=g.data.weight if occupied else 0.0
			if occupied and g.data.distance>0: value*=preload("res://addons/blendity_livelink/volumes/depth.gd").weight(actor.position,g.sensors,g.data.distance)
			samples[id].append(value)
	state.weights=[]
	for id in samples:
		state.weights.append([spec.id,id,samples[id]])
	state.weights.sort()
	state.events=events.duplicate(true)
func rays(state):
	var owner = Applier._part(a.objects[134],"collider")
	var space = root.world_3d.direct_space_state
	var trace=[]
	state.rays=[]
	for step_id in 20:
		for radius in [30,50,75,100,125,150,160,175,200,220]:
			for fract in [.02,.10,.25,.5,.75,.90,.98]:
				var phi=(step_id+fract)*.2356194490192345
				var point=Vector3(4-radius*.01*cos(phi),.175*(step_id+1),-14+radius*.01*sin(phi))
				var query=PhysicsRayQueryParameters3D.create(point+Vector3.UP*.01,point-Vector3.UP*.01)
				query.hit_back_faces=false
				var h=space.intersect_ray(query)
				state.rays.append(h.get("collider")==owner and h.normal.y>.99)
				trace.append([point,h.get("position"),h.get("normal")])
	save("godot-rays.json",trace)
func traverse(state):
	var courses=[[Vector3(-26,0,-9.5)],[Vector3(6,0,10.95)],[Vector3(27.5,0,0)],[Vector3(2.4,0,-15.5)]]
	for i in 20:
		var y=.175*(i+1)
		var z=.35*(i+.5)
		var phi=.235619449*(i+.5)
		courses[0].append(Vector3(-26,y,-8.5+z))
		courses[3].append(Vector3(4-1.6*cos(phi),y,-14+1.6*sin(phi)))
		if i<10:
			courses[1].append(Vector3(6,y,11.75+z))
			courses[2].append(Vector3(27.5,y,1.5+z))
		else:
			if i==10:
				courses[1].append(Vector3(6,1.75,16.25))
				courses[2].append_array([Vector3(27.5,1.75,6),Vector3(25.5,1.75,6)])
			y=1.70625+.179375*(i-9)
			courses[1].append(Vector3(5-(z-3.5),y,16.25))
			courses[2].append(Vector3(25.5,y,5-(z-3.5)))
	courses[0].append_array([Vector3(-26,3.5,-1),Vector3(-26,3.5,0),Vector3(-23,3.5,0)])
	courses[1].append_array([Vector3(1,3.5,16.25),Vector3(0,3.5,16.25),Vector3(0,3.5,9)])
	courses[2].append_array([Vector3(25.5,3.5,1),Vector3(25.5,3.5,0),Vector3(23,3.5,0)])
	courses[3].append_array([Vector3(3.5,3.5,-15.6),Vector3(0,3.5,-15.6),Vector3(0,3.5,-9)])
	var space=root.world_3d.direct_space_state
	state.support=[]
	var trace=[]
	for hz in [30,60,120]:
		for speed in [1.4,2.0]:
			for course in courses:
				for sign_dir in [1,-1]:
					var n=0
					var miss=0
					var edge=0
					var height=course.front().y
					var err=0.0
					for k in range(1,course.size()):
						var p=course[k-1]
						var q=course[k]
						var steps=ceil(p.distance_to(q)*hz/speed)
						for j in steps:
							var goal=p.lerp(q,(j+1.0)/steps)
							var probe=Vector3(goal.x,height,goal.z)
							var query=PhysicsRayQueryParameters3D.create(probe+Vector3.UP*.27,probe-Vector3.UP*.27)
							query.hit_back_faces=false
							var h=space.intersect_ray(query)
							if h.is_empty():
								edge+=1
								for off in [Vector3.LEFT,Vector3.RIGHT,Vector3.FORWARD,Vector3.BACK]:
									var shift=off*.01
									query.from=probe+Vector3.UP*.27+shift
									query.to=probe-Vector3.UP*.27+shift
									h=space.intersect_ray(query)
									if not h.is_empty() and h.normal.y>.8:break
							if h.is_empty() or h.normal.y<.8:
								if miss==0: print("SUPPORT MISS ",probe, " ", h)
								miss+=1
							else: height=h.position.y
							if abs(height-goal.y)>.25 and err<=.25: print("HIGH ",goal," ",height," ", h.collider.get_parent().name)
							err=max(err,abs(height-goal.y))
							n+=1
					state.support.append(miss==0 and err<.26)
					trace.append([hz,speed,course.front(),sign_dir,n,miss,err,height,edge])
					course.reverse()
	print("SUPPORT ",state.support.count(true))
	save("godot-support.json",trace)
	controller_walks(courses)

# A body exception covers every shape. Only accept the single generated Walker.
func landing_walker():
	var walker=a.objects.get(305)
	if not is_instance_valid(walker) or walker.name!="Walker" or not walker.is_visible_in_tree(): return null
	var candidate=null
	for solid in walker.get_children():
		if not solid is StaticBody3D or solid.get_meta("blendity_part","")!="collider": continue
		if candidate or not solid.get_meta("blendity_generated",false): return null
		if solid.get_child_count()!=1 or solid.get_shape_owners().size()!=1: return null
		if solid.shape_owner_get_shape_count(solid.get_shape_owners()[0])!=1: return null
		var shape=solid.get_child(0)
		if not shape is CollisionShape3D or shape.disabled or not shape.shape is CapsuleShape3D: return null
		if shape.get_meta("blendity_collider_id","missing")!="": return null
		if not is_equal_approx(shape.shape.radius,.3) or not is_equal_approx(shape.shape.height,1.8): return null
		if not shape.global_basis.is_equal_approx(Basis.IDENTITY): return null
		if not shape.global_position.is_equal_approx(Vector3(-26,.905,-9.5)): return null
		candidate=solid
	return candidate

func controller_walks(courses):
	var walker=landing_walker()
	var walks=[]
	var samples=[]
	for i in courses.size():
		for direction in ["up","down"]:
			var path=courses[i].duplicate()
			if direction=="down":path.reverse()
			var body=CharacterBody3D.new()
			var capsule=CollisionShape3D.new()
			capsule.shape=CapsuleShape3D.new()
			capsule.shape.radius=.18
			capsule.shape.height=1.7
			capsule.position.y=.85
			body.add_child(capsule)
			body.position=path.front()+Vector3.UP*.04
			root.add_child(body)
			if i==0:
				if walker: body.add_collision_exception_with(walker)
				print("Stair 1 ",direction," Walker 305 pair ignored ",walker!=null and body.get_collision_exceptions().has(walker))
			var ticks=0
			var reached=false
			for target in path:
				reached=false
				for frame in 420:
					var delta=target-body.position
					delta.y=0
					var start_y=body.position.y
					body.move_and_collide(Vector3.UP*.26)
					body.move_and_collide(delta.limit_length(.03))
					var floor_hit=body.move_and_collide(Vector3.DOWN*(body.position.y-start_y+.28))
					ticks+=1
					samples.append([i,direction,ticks,body.position])
					if not floor_hit:break
					var remaining=target-body.position
					remaining.y=0
					if delta.length()<.045 and remaining.length()<.045 and abs(target.y-body.position.y)<.27:
						reached=true
						break
				if not reached:break
			walks.append({"stair":i+1,"direction":direction,"method":"controller","ticks":ticks,"reached":reached})
			body.free()
	save("godot-track.json",samples)
	save("godot-walks.json",walks)
func crossing(state,kind):
	var runtime=a.root.get_node("BlendityVolumes")
	bind_events(runtime)
	root.remove_child(a.root)
	root.add_child(a.root)
	await physics_frame
	state.syncEvents=events.duplicate(true)
	var samples=[]
	var winner=[]
	var actor=CharacterBody3D.new()
	var shape=CollisionShape3D.new()
	shape.shape=SphereShape3D.new()
	shape.shape.radius=.01
	actor.add_child(shape)
	actor.position=Vector3(500,500,500)
	root.add_child(actor)
	var n=1
	if kind=="northlight":
		var space=root.world_3d.direct_space_state
		for offset in [0.0,1.4]:
			var p=Vector3(-4.875-offset,1,.6)
			var h=space.intersect_ray(PhysicsRayQueryParameters3D.create(p,p+Vector3.BACK*4.2))
			if offset==0: state.doorClear=h.is_empty()
			else: state.wallBlocked=not h.is_empty() and h.position.z>1.8 and h.position.z<2.2
			save("wall-%s.json"%offset,[p,p+Vector3.BACK*4.2,h.get("position"),h.get("normal")])
	elif kind=="freight": n=48
	else:
		n=96
		state.labels=[]
		state.priorities=[]
		for id in state.groups:
			var group=a.volumes.groups[id]
			state.labels.append(group.name)
			state.priorities.append(int(group.priority))
		if runtime._groups.has("300") and a.volumes.groups["300"].effects:
			runtime.bind_audio(actor,"Master",a.volumes.groups["300"].effects[0].key)
	save("godot-groups.json",a.volumes.groups)
	Engine.physics_ticks_per_second=300
	for i in n:
		var point=Vector3.ZERO
		if kind=="northlight":
			if not runtime._groups.has("300"): break
			point=runtime._groups["300"].sensors[0].global_position
		elif kind=="freight": point=Vector3(-10*(i%2),1,0)
		elif i%3==0: point=Vector3(1 if i%6==0 else -10,1,0)
		elif i%3==1: point=Vector3(0,7,0)
		else: point=Vector3(-1,1,0)
		actor.set_meta("actor_id",str(400+i))
		if extra and kind=="freight": extra.begin_trigger(actor)
		for k in 4:
			step=i*4+k
			actor.position=point if k in [1,2] else point+Vector3.UP*50
			for frame in 5: await physics_frame
			if k!=2: continue
			var active=[]
			for key in runtime._occupied:
				if key[1]==actor.get_instance_id(): active.append(key[0])
			var gain=db_to_linear(AudioServer.get_bus_volume_db(0))
			samples.append([step,actor.position,active,gain])
			if kind=="festival":
				var win=""
				for id in active:
					for e in runtime._groups[id].data.effects:
						if e.fields.has("gain") and abs(e.fields.gain.value-gain)<.0001: win=id
				winner.append(win)
		if extra and kind=="freight": extra.end_trigger("300",true)
	save("godot-crossings.json",samples)
	state.events=events.duplicate(true)
	if kind=="festival": state.winners=winner
