import bpy,sys,os,socket,json,time,select
from pathlib import Path
base=Path(__file__).resolve().parent
sys.path[:0]=[str(base/'bridges/blender'),str(base/'tools/vg124/live')]
from blendity_livelink import discovery,stream,apply
from blender_probe import snapshot
root=Path(os.environ["VG_RUN"])
ap=apply.Applier(bpy.context.scene)
reader=stream.Stream()
def read(file):
    try:return int((root/file).read_text(encoding="ascii"))
    except (OSError,ValueError):return 0
start=time.monotonic()
while not read('port.txt'):
    if time.monotonic()-start>240:raise RuntimeError('no port')
    time.sleep(.05)
with socket.create_connection(('127.0.0.1',read('port.txt')),timeout=6) as sock:
    sock.sendall(discovery.hello('Blender'))
    tick=sample=0
    quiet=time.monotonic()
    count=0
    with (root/'blender.wire').open('wb') as f:
        while not (root/'done.txt').exists():
            if time.monotonic()-start>720:raise RuntimeError('timeout')
            t=read('tick.txt')
            if t>tick:tick=t; quiet=time.monotonic()
            if select.select([sock],[],[],.02)[0]:
                data=sock.recv(1024*256)
                if not data:
                    time.sleep(.2)
                    if (root/'done.txt').exists():break
                    raise RuntimeError('sender disconnected')
                f.write(data)
                reader.feed(data)
                for m,att in reader.messages():
                    ap.apply(m,att)
                    count+=1
                quiet=time.monotonic()
            if tick>sample and count and not reader.pending_bytes() and time.monotonic()-quiet>.65:
                state=snapshot(ap.objects.values())
                state.update(tick=tick,syncEvents=[],actions=[])  # metadata receiver has no runtime
                if tick==2 and os.environ['VG_CASE']=='festival':
                    groups={j['group']:j for obj in ap.objects.values() for j in json.loads(obj.get('blendity_vg1','{}')).get('groups',[])}
                    state['labels']=[groups[i]['name'] for i in sorted(groups)]
                    state['priorities']=[groups[i]['priority'] for i in sorted(groups)]
                print('TICK' ,tick,count,len(state['parts']),state['groups'],state['members'],flush=True)
                (root/f'blender-{tick}.json').write_text(json.dumps(state))
                (root/f'blender-{tick}.ok').touch()
                sample=tick
