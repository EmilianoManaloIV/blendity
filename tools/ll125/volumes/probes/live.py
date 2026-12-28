import unreal as ue
import errno, os, time, traceback, math, json
from pathlib import Path
root=Path(os.environ["VG_FOLDER"])
case=os.environ["VG_CASE"]
levels=ue.get_editor_subsystem(ue.LevelEditorSubsystem)
offline=os.environ.get("VG_OFFLINE")=="1"
supplement=os.environ.get("VG_SUPPLEMENT")=="1" and case in ("mixed","freight","controls","wall","offline","legacy","effects")
if offline!=(case=="offline") or (offline and not supplement):
 raise RuntimeError("wrong offline launch")
if supplement:
 import runpy
 helpers=runpy.run_path(str(Path(os.environ["VG_ROOT"])/"ue_volume.py"))
 journal=helpers["Journal"](root,case)
 atomic=helpers["atomic"]
 map_file=Path(os.environ["VG_ROOT"])/"Live/Content/Probe_wall.umap"
if offline:
 if not levels.load_level("/Game/Probe_wall"):raise RuntimeError("cannot reopen wall")
elif not levels.new_level("/Game/Probe_"+case):
 raise RuntimeError("cannot create disposable level")
world=ue.get_editor_subsystem(ue.UnrealEditorSubsystem).get_editor_world()
def cmd():
 if (root/'unreal-request').exists():
  if not levels.save_current_level():raise RuntimeError("cannot save scratch level")
  (root/'state-unreal.txt').unlink(missing_ok=True)
 ue.SystemLibrary.execute_console_command(world,'Blendity.ObserveHub')
def walk(step,rows,result,byid):
 if case=='northlight' and step==1:
  samples=[[] for _ in range(48)]
  for line in (root/'ue-support.txt').read_text().splitlines():
   i,hit,h=line.split()
   samples[int(i)].append(int(hit))
  result['support']=[bool(parts) and all(parts) for parts in samples]
  (root/'ue-stairs.txt').unlink()
 if step!=2 or case not in ['northlight','freight','festival']:return
 labels={};priority={};centers={};channels={}
 for row in rows:
  r=row.split()
  if r[0]=='effect' and len(r)>4 and r[2]=='audio':channels[r[1]]=r[3:5]
  if r[0]=='center':centers[r[2]]=tuple(map(float,r[3:]))
  if r[0]=='label':labels[r[1]]=' '.join(r[3:]);priority[r[1]]=int(r[2])
 if case=='northlight':
  target=byid['7']
  ignore=[a for a in ue.GameplayStatics.get_all_actors_of_class(world,ue.StaticMeshActor) if a!=target]
  def blocked(x):
   return ue.SystemLibrary.line_trace_single(world,ue.Vector(150,100*x,100),ue.Vector(270,100*x,100),ue.TraceTypeQuery.ECC_VISIBILITY,False,ignore,ue.DrawDebugTrace.NONE,False) is not None
  result.update(doorClear=not blocked(4.875),wallBlocked=blocked(6.275))
  points=[next(iter(centers.values()))]
 elif case=='freight':points=[centers[str(9001+i%2)] for i in range(48)]
 else:
  result.update(labels=[labels[k] for k in sorted(labels)],priorities=[priority[k] for k in sorted(labels)])
  points=[([(-1,1,0),centers['9002']][(i//3)%2],centers['9003'],centers['9004'])[i%3] for i in range(96)]
 out=(1000,1000,1000)
 (root/'ue-route.txt').write_text(' '.join(str(x) for p in points for xyz in [out,p,p,out] for x in xyz))
 req=root/'unreal-request'
 req.touch()
 try:cmd()
 finally:req.unlink()
 state=(root/'state-unreal.txt').read_text()
 (root/'unreal-route.txt').write_text(state)
 events=[];strength={}
 for row in state.splitlines():
  r=row.split()
  if r[0]!='sample':continue
  g=r[1];tick=int(r[2])
  if r[4]!='-':events.append([tick,str(400+tick//4),g,r[4]])
  if tick%4==2 and float(r[3])>0 and g in channels and channels[g]==channels.get(sorted(channels)[0]):strength.setdefault(tick,[]).append((priority[g],g))
 result['events']=sorted(events)
 if case=='festival':result['winners']=[max(strength[t])[1] for t in sorted(strength)]

def capture(step):
 native=root/'ue-native.txt'
 native.unlink(missing_ok=True)
 marker=root/'ue-step'
 with marker.open('x') as f:f.write(str(step))
 try:
  if offline:
   ue.SystemLibrary.execute_console_command(world,'Blendity.ObserveHub')
   rows=[]
  else:
   req=root/'unreal-request'
   req.touch(exist_ok=False)
   try:cmd()
   finally:req.unlink()
   rows=(root/'state-unreal.txt').read_text(encoding='utf8').splitlines()
   if case=='wall' and step==3 and not levels.save_current_level():
    raise RuntimeError("cannot save refreshed wall")
  return journal.record(step,rows,map_file)
 finally:marker.unlink()

def obs(step):
 if supplement:
  capture(step)
  return baseline(step)
 req=root/'unreal-request'
 req.touch()
 try:cmd()
 finally:req.unlink()
 return baseline(step)

def baseline(step):
 f=root/'state-unreal.txt'
 rows=f.read_text().splitlines()
 (root/f'unreal-{step}.txt').write_text('\n'.join(rows))
 count,baked=map(int,rows[0].split())
 groups={};members=[];weights={};events=[];parts=[];meshes=[];byid={}
 for row in rows[1:]:
  r=row.split()
  if r[0]=='group':
   assert r[3:]==['0','0'],r
   groups[r[1]]=int(r[2])
  if r[0]=='member' and groups[r[1]] and int(r[5]):
   members.append([r[1],r[2],r[3] if r[3]!='0' else r[4]])
  if r[0]=='sample':
   weights.setdefault(r[1],[]).append(float(r[3]))
   if r[4]!='-':events.append([int(r[2]),actorid,r[1],r[4]])
 pawn=getattr(ue.CollisionChannel,next(k for k in dir(ue.CollisionChannel) if k.upper().endswith('PAWN')))
 for a in ue.GameplayStatics.get_all_actors_of_class(world,ue.StaticMeshActor):
  for tag in a.tags:
   if not str(tag).startswith('BlendityId:'):continue
   owner=str(tag).split(':')[1];byid[owner]=a
   comp=a.static_mesh_component
   if not comp.static_mesh or comp.get_collision_enabled()==ue.CollisionEnabled.NO_COLLISION:continue
   body=comp.static_mesh.get_editor_property('body_setup')
   if not body:continue
   if body.get_editor_property('collision_trace_flag').value==3:meshes.append(owner)
   trigger=comp.get_collision_response_to_channel(pawn).value==1
   agg=body.get_editor_property('agg_geom')
   for kind in ['box_elems','sphere_elems','sphyl_elems','convex_elems']:
    for el in agg.get_editor_property(kind):
     name=str(el.get_editor_property('name'))
     if name.startswith('BlendityLink:') and name[13:].isdigit():parts.append([owner,name[13:],trigger])
 result=dict(groups=sorted(groups),members=sorted(members),parts=sorted(parts),meshes=sorted(meshes),tick=step,actions=[],syncEvents=[],messages=count,baked=baked)
 if case=='mansion':
  result.update(events=sorted(events),weights=[[actorid,key,w] for key,w in sorted(weights.items())])
 walk(step,rows,result,byid)
 if case=='northlight' and step==1:
  target=next(a for a in byid.values() if a.get_actor_label()=='Helical stair')
  ignore=[a for a in ue.GameplayStatics.get_all_actors_of_class(world,ue.StaticMeshActor) if a!=target]
  rays=[]
  for i in range(20):
   for r in [30,50,75,100,125,150,160,175,200,220]:
    for f in [.02,.1,.25,.5,.75,.9,.98]:
     phi=(i+f)*.2356194490192345
     x,y,z=-1400+r*math.sin(phi),-400+r*math.cos(phi),17.5*(i+1)
     h=ue.SystemLibrary.line_trace_single(world,ue.Vector(x,y,z+1),ue.Vector(x,y,z-1),ue.TraceTypeQuery.ECC_VISIBILITY,False,ignore,ue.DrawDebugTrace.NONE,False)
     rays.append(h is not None)
  result['rays']=rays
 return result
def next_tick(path,last):
 # No existence check. A missing marker or Windows sharing conflict can
 # wait for the next Slate frame under the same overall deadline.
 try:
  data=path.read_bytes()
 except FileNotFoundError:
  return last
 except OSError as error:
  code=getattr(error,'winerror',None)
  if code in (32,33):return last
  # Windows CRT open may report a sharing violation as EACCES alone.
  if os.name=='nt' and code is None and error.errno==errno.EACCES:return last
  raise
 digits=data.removesuffix(b'\r\n' if data.endswith(b'\r\n') else b'\n')
 if digits==data or not digits.isdigit() or digits.startswith(b'0'):
  raise ValueError(f'invalid tick marker {data!r}')
 step=int(digits)
 if step>last+1:raise ValueError(f'skipped tick after {last}: {step}')
 return max(last,step)

def run():
 global actorid
 if offline:
  capture(4)
  (root/'unreal-offline.finished').touch()
  return
 if case=='northlight':(root/'ue-stairs.txt').write_bytes((Path(os.environ['VG_ROOT'])/'stairs.txt').read_bytes())
 if case=='mansion':
  a=json.loads(Path(os.environ["VG_MANSION"]).read_text())["actors"][0];actorid=a["id"]
  (root/'ue-route.txt').write_text(' '.join(str(x) for p in a['path'] for x in p))
 while not (root/'port.txt').exists():yield
 last=0
 while not (root/'done.txt').exists():
  cmd()
  step=next_tick(root/'tick.txt',last)
  if step>last:
   start=time.monotonic()
   while time.monotonic()-start<1.25:
    cmd();yield
   if case=='mansion':
    obs('presync')
    r=root/'unreal-reconnect';r.touch();cmd();r.unlink()
    start=time.monotonic()
    while time.monotonic()-start<1.6:cmd();yield
   if supplement and case not in ("mixed","freight"):
    token=capture(step)
    reconnect=(case,step) in (("wall",1),("controls",6))
    if reconnect:(root/'ue-wait-close').touch(exist_ok=False)
    atomic(root/f'unreal-{step}.ok',token)
    if reconnect:
     while not (root/'ue-closed.txt').exists():
      cmd();yield
     (root/'ue-wait-close').unlink()
     atomic(root/'unreal.closed',token)
     while not (root/'port2.txt').exists():yield
   else:
    result=obs(step)
    (root/f'unreal-{step}.json').write_text(json.dumps(result))
    (root/f'unreal-{step}.ok').touch()
   last=step
  yield
 cmd()
 (root/'unreal.finished').touch()
steps=run()
deadline=time.monotonic()+540
def tick(delta):
 # Saving the level can pump another Slate tick inside next(steps).
 if steps.gi_running:return
 try:
  if time.monotonic()>deadline:raise TimeoutError()
  next(steps);return
 except StopIteration:pass
 except Exception:
  (root/'unreal.failure').write_text(traceback.format_exc())
  if supplement and not offline:
   ue.SystemLibrary.execute_console_command(world,'Blendity.EndHubListeners')
 ue.unregister_slate_post_tick_callback(handle)
 ue.EditorPythonScripting.set_keep_python_script_alive(False)
handle=ue.register_slate_post_tick_callback(tick)
ue.EditorPythonScripting.set_keep_python_script_alive(True)
