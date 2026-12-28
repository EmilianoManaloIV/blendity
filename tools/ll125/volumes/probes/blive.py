# SPDX-License-Identifier: GPL-2.0-or-later
"""Staged Blender volume probe. Supplements require the isolated 1381 launcher."""
import hashlib
import json
import os
from pathlib import Path
import select
import socket
import sys
import time
import uuid

base = Path(__file__).resolve().parent
sys.path[:0] = [str(base/'bridges/blender'), str(base/'tools/vg124/live')]
import blender_probe as probe
from blender_probe import snapshot


def baseline(root):
    import bpy
    from blendity_livelink import discovery, stream, apply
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


PHASES = {
    "mixed": ["mixed"] * 6, "freight": ["freight"] * 2,
    "controls": "mansion enabled triggerOff primitiveOff meshOff disabled disabledReconnect restored".split(),
    "wall": ["before", "reconnected", "refreshed"], "legacy": ["legacy"],
    "effects": ["effects", "changed"],
}


def marker(path, token):
    temp = path.with_suffix(".tmp")
    with temp.open("x", encoding="ascii") as file:
        file.write(token)
    if path.exists():
        raise ValueError("spent marker")
    temp.rename(path)


def plan_for(root, case):
    if case in ("mixed", "freight"):
        return dict(session=root.as_posix(), phases=PHASES[case])
    plan = json.loads((root/"plan.json").read_bytes())
    if plan["case"] != case or plan["phases"] != PHASES[case] or not plan["session"]:
        raise ValueError("wrong volume plan")
    if case in ("wall", "controls") and plan["reconnectedSession"] in ("", plan["session"]):
        raise ValueError("missing fresh session")
    return plan


def camera(scene, tick):
    from blendity_livelink import volume_preview
    # The disposable project's trusted binding is independent of received data.
    hall = dict(id="42", key="hall", label="Hall", purpose="post_processing",
                version=1, fields={"exposure": dict(type="number", value=2.0)})
    cases = {"bound": True, "disabled": False, "missing": None} if tick == 1 else {"changed": True}
    samples = {}
    for name, enabled in cases.items():
        bindings = [] if enabled is None else [("100", hall, enabled)]
        samples[name] = probe.exposure(scene, volume_preview, "100", bindings)
    return samples


def project(root):
    path = root/"blender/wall.blend"
    if path.resolve() != path or not path.is_file() or path.stat().st_nlink != 1:
        raise ValueError("invalid saved project")
    return dict(savedPath=path.relative_to(root).as_posix(),
                savedSha256=hashlib.sha256(path.read_bytes()).hexdigest())


def observe(root, case, tick, session, generation, transport):
    import bpy
    bpy.context.view_layer.update()
    scene = bpy.context.scene
    owners = probe.metadata(scene)
    phase = PHASES[case][tick-1] if generation else "offline"
    name = f"blender/{tick}.raw.json"
    header = dict(engine="blender", case=case, phase=phase, tick=tick, session=session,
                  generation=generation, pid=os.getpid(), raw=name)
    raw = dict(header, owners=owners, transport=transport, monotonic=time.monotonic())
    topics = {"sessions": transport} if generation else {}
    gaps = ["Blender metadata only, no gameplay callbacks or installed cell references"]
    if case in ("mixed", "wall"):
        box = raw["box"] = probe.box_state(scene)
        if case == "mixed":
            independent = (not box["managed"] and box["parent"] is None and box["type"] == "MESH"
                           and box["dimensions"] == [1, 1, 2]
                           and [row[3] for row in box["world"][:3]] == [-30, 0, 1])
            topics["mixed"] = dict(independentSolid=independent, box=box)
        else:
            data = topics["wall"] = probe.wall_data(owners, box)
            data.update(manualManaged=box["managed"], networkConnected=bool(transport))
            if tick == 3:
                path = root/"blender/wall.blend"
                if path.exists() or path.is_symlink() or "FINISHED" not in bpy.ops.wm.save_as_mainfile(
                        filepath=str(path), check_existing=True, copy=True):
                    raise ValueError("wall save failed")
            if tick >= 3:
                raw["project"] = project(root)
                data.update(raw["project"])
            if "firstXmm" not in data:
                gaps.append("wall metadata incomplete")
    elif case == "controls" and tick == 1:
        topics["mansion"] = dict(profiles=probe.profiles(owners))
        gaps.append("VG1 lacks per-part labels")
    elif case == "controls":
        topics["toggles"] = probe.toggles(owners)
        if len(topics["toggles"]) != 3:
            gaps.append("missing owner or unrecognized collider")
    elif case == "legacy":
        topics["legacy"] = dict(traffic=bool(owners), groups=snapshot(scene.objects)["groups"])
    elif case == "effects":
        samples = raw["preview"] = camera(scene, tick)
        topics["effects"] = dict(samples=samples)
        presets = probe.camera_presets(samples)
        if presets:
            topics["effects"]["camera"] = presets
        else:
            gaps.append("exposure control incomplete")
    topics["gaps"] = dict(reason=". ".join(gaps))
    with (root/name).open("x", encoding="utf8") as file:
        json.dump(raw, file, allow_nan=False)
    for topic, data in topics.items():
        path = root/"blender"/(topic+".jsonl")
        if path.resolve() != path or (path.exists() and path.stat().st_nlink != 1):
            raise ValueError("linked journal")
        with path.open("a", encoding="utf8") as file:
            print(json.dumps(dict(header, data=data), allow_nan=False), file=file)


def offline(root):
    import bpy
    raw = json.loads((root/"blender/3.raw.json").read_bytes())
    if (raw["pid"] == os.getpid() or raw["phase"] != "refreshed"
            or raw["session"] != plan_for(root, "wall")["reconnectedSession"]
            or raw["generation"] != 2 or raw["tick"] != 3 or raw["case"] != "wall"
            or raw["project"] != project(root) or not (root/"done.txt").exists()):
        raise ValueError("offline requires fresh process and intact saved wall")
    path = root/raw["project"]["savedPath"]
    if "FINISHED" not in bpy.ops.wm.open_mainfile(filepath=str(path), load_ui=False, use_scripts=False):
        raise ValueError("offline open failed")
    observe(root, "wall", 4, "offline", 0, None)


def number(path):
    try:
        return int(path.read_text(encoding="ascii"))
    except (FileNotFoundError, ValueError):
        return 0


class Sync:
    """A framed sync_end alone cannot prove that every declared owner arrived."""
    def __init__(self):
        self.started = False
        self.expected = None
        self.owners = set()
        self.complete = False

    def accept(self, msg):
        kind = msg["t"]
        if kind == "hello":
            if self.started or msg.get("protocol") != "blendity-livelink/1":
                raise ValueError("unexpected sender hello")
            self.started = True
        elif kind == "sync":
            count = msg.get("objects")
            if not self.started or self.expected is not None or type(count) is not int or count < 0:
                raise ValueError("invalid sync header")
            self.expected = count
            self.owners.clear()
            self.complete = False
        elif kind == "object" and self.expected is not None:
            oid = msg.get("id")
            if type(oid) is not int or oid <= 0 or oid in self.owners:
                raise ValueError("invalid sync owner")
            self.owners.add(oid)
        elif kind == "sync_end":
            if len(self.owners) != self.expected:
                raise ValueError("incomplete owner inventory")
            self.expected = None
            self.complete = True


def connect(root, case, generation, first, last, session, reconnect):
    import bpy
    from blendity_livelink import discovery, stream, apply
    port_file = root/("port.txt" if generation == 1 else "port2.txt")
    deadline = time.monotonic() + 420
    while not (port := number(port_file)):
        if time.monotonic() >= deadline:
            raise TimeoutError("volume port")
        time.sleep(.05)
    if generation == 2 and port == number(root/"port.txt"):
        raise ValueError("reused volume port")
    offer = json.loads(discovery.hello("Blender"))
    if case == "legacy":
        del offer["vg"]
    hello = (json.dumps(offer) + "\n").encode()
    caps = list(offer["caps"])
    if offer.get("vg") == 1:
        caps.append("vg124")
    name = "blender.wire" if generation == 1 else "blender-2.wire"
    ap = apply.Applier(bpy.context.scene)
    reader = stream.Stream()
    sync = Sync()
    tick = first - 1
    sampled = tick
    quiet = time.monotonic()
    with socket.create_connection(("127.0.0.1", port), timeout=6) as sock, (root/name).open("xb") as wire:
        with (root/f"blender/{generation}.hello").open("xb") as out:
            out.write(hello)
        sock.sendall(hello)
        while time.monotonic() < deadline:
            current = number(root/"tick.txt")
            if current and current < tick:
                raise ValueError("regressed volume tick")
            if current > tick:
                if current != sampled + 1 or current > last:
                    raise ValueError("skipped volume tick")
                tick = current
                quiet = time.monotonic()
            if select.select([sock], [], [], .02)[0]:
                chunk = sock.recv(262144)
                if not chunk:
                    if sampled != last or reader.pending_bytes() or ap.seen is not None:
                        raise ValueError("early volume EOF")
                    break
                wire.write(chunk)
                reader.feed(chunk)
                for msg, att in reader.messages():
                    sync.accept(msg)
                    ap.apply(msg, att)
                quiet = time.monotonic()
            if tick == sampled or reader.pending_bytes() or time.monotonic() - quiet <= .65:
                continue
            counts = ap.counts
            if not sync.complete or ap.seen is not None:
                continue
            if counts["sync"] != counts["sync_end"]:
                raise ValueError("incomplete sync")
            wire.flush()
            info = dict(port=port, capabilities=caps, syncEnd=True, wire=name, bytes=wire.tell(),
                        offer=offer, counts=dict(counts), endpoint=sock.getsockname(),
                        syncedOwners=sorted(sync.owners))
            observe(root, case, tick, session, generation, info)
            if case in ("mixed", "freight"):
                state = snapshot(ap.objects.values())
                state.update(tick=tick, syncEvents=[], actions=[])  # original metadata-only baseline
                with (root/f"blender-{tick}.json").open("x") as out:
                    json.dump(state, out)
            marker(root/f"blender-{tick}.ok", session if case not in ("mixed", "freight") else "")
            sampled = tick
            deadline = time.monotonic() + 420
        else:
            raise TimeoutError("volume EOF or tick")
    if reconnect:
        marker(root/"blender.closed", session)
    else:
        while not (root/"done.txt").exists():
            if time.monotonic() >= deadline:
                raise TimeoutError("sender completion")
            time.sleep(.05)


def main():
    import bpy
    root = Path(os.environ["VG_RUN"])
    case = os.environ["VG_CASE"]
    if os.environ.get("VG_SUPPLEMENT") == "1":
        if (not root.is_absolute() or root.resolve() != root
                or Path(os.environ.get("VG_FOLDER", root)) != root):
            raise ValueError("invalid volume folder")
    if os.environ.get("VG_OFFLINE") == "1" or case == "offline":
        if (case != "offline" or os.environ.get("VG_OFFLINE") != "1"
                or os.environ.get("VG_SUPPLEMENT") != "1" or root.name != "wall"):
            raise ValueError("invalid offline launch")
        return offline(root)
    if case in ("mansion", "northlight", "festival") or (
            os.environ.get("VG_SUPPLEMENT") != "1" and case in ("mixed", "freight")):
        return baseline(root)
    if os.environ.get("VG_SUPPLEMENT") != "1" or case not in PHASES:
        raise ValueError("supplemental launcher required")
    if root.name != case:
        raise ValueError("invalid case root")
    plan = plan_for(root, case)
    if (list(root.glob("blender-*.ok")) or list(root.glob("blender-*.json"))
            or any((root/name).exists() for name in ("blender.closed", "done.txt", "port2.txt",
                                                     "blender.wire", "blender-2.wire"))):
        raise ValueError("spent volume case")
    (root/"blender").mkdir()
    if case in ("wall", "mixed"):
        center = (-30, 0, 1) if case == "mixed" else (.125, 0, 0)
        bpy.ops.mesh.primitive_cube_add(size=1, location=center)
        obj = bpy.context.object
        obj["probe_box_id"] = uuid.uuid4().hex
        if case == "mixed":
            obj.scale = (1, 1, 2)
    last = len(plan["phases"])
    split = {"controls": 6, "wall": 1}.get(case, last)
    connect(root, case, 1, 1, split, plan["session"], split != last)
    if split != last:
        connect(root, case, 2, split+1, last, plan["reconnectedSession"], False)


if __name__ == "__main__":
    main()
