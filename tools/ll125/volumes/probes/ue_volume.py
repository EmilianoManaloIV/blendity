# SPDX-License-Identifier: GPL-2.0-or-later
"""Disposable Unreal volume observations. Also loaded by the CPU stager."""
import hashlib
import json
import os
import re
from pathlib import Path
import shutil


def require(ok, reason):
    if not ok:
        raise RuntimeError(reason)


def stage_client(plugin):
    """Instrument only the private Lobby copy before the stage manifest is hashed."""
    plugin = Path(plugin)
    path = plugin/"Source/BlendityLiveLink/Private/BlendityLinkClient.cpp"
    project = plugin.parent.parent
    require(plugin.parts[-2:] == ("Plugins", "BlendityLiveLink") and
            (project/"Lobby.uproject").is_file() and
            (path.parent/"HubVolumeHandler.h").is_file() and
            path.resolve() == path.absolute() and path.stat().st_nlink == 1,
            "expected fresh disposable Lobby plugin")
    source = path.read_text(encoding="utf8")
    changes = [
        ('#include "Editor.h"', '#include "Editor.h"\n#include "Misc/FileHelper.h"\n#include "BlendityVolumeGroup.h"'),
        ('const std::string Hello =', 'std::string Hello ='),
        ('int32 Sent = 0;', r'''if (FPlatformMisc::GetEnvironmentVariable(TEXT("VG_SUPPLEMENT")) == TEXT("1") &&
            FPlatformMisc::GetEnvironmentVariable(TEXT("VG_CASE")) == TEXT("legacy"))
        {
            const std::string Flag = ",\"vg\":1";
            const auto At = Hello.find(Flag);
            if (At == std::string::npos) { Disconnect(); return; }
            Hello.erase(At, Flag.size());
        }
        int32 Sent = 0;'''),
        ('Messages = 0;', r'''Messages = 0;
        if (FPlatformMisc::GetEnvironmentVariable(TEXT("VG_SUPPLEMENT")) == TEXT("1"))
            FFileHelper::SaveStringToFile(UTF8_TO_TCHAR(Hello.c_str()),
                *(FPlatformMisc::GetEnvironmentVariable(TEXT("VG_FOLDER")) / TEXT("ue-hello.jsonl")),
                FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);'''),
        ('Applier->Apply(M);', r'''Applier->Apply(M);
            // The disposable gameplay observer consumes each applied state
            // before another frame can replace or retire it.
            extern void HubGameplayApplied(const blendity_link::vg1::Receiver&, int32, bool,
                TFunctionRef<bool(const blendity_link::Json&, TArray<FBlendityVolumeMember>&)>);
            HubGameplayApplied(Applier->Volumes, Messages + 1, M.type == "sync_end",
                [this](const blendity_link::Json& Group, TArray<FBlendityVolumeMember>& Members) {
                    return Applier->ResolveVolumeMembers(Group, Members);
                });
            if (M.type == "sync_end" && FPlatformMisc::GetEnvironmentVariable(TEXT("VG_SUPPLEMENT")) == TEXT("1"))
                FFileHelper::SaveStringToFile(FString::Printf(TEXT("%d %d\n"), Port, Messages + 1),
                    *(FPlatformMisc::GetEnvironmentVariable(TEXT("VG_FOLDER")) / TEXT("ue-sync.txt")),
                    FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);''')]
    for old, new in changes:
        require(source.count(old) == 1, "unexpected staged client layout " + old)
        source = source.replace(old, new)
    path.write_text(source, encoding="utf8")


def atomic(path, token):
    require(not path.exists(), "stale receipt " + path.name)
    temp = path.with_suffix(path.suffix + ".tmp")
    with temp.open("x", encoding="utf8") as stream:
        stream.write(token)
    temp.rename(path)


def lines(path):
    return path.read_text(encoding="utf-8-sig").splitlines()


def transport(root, generation, count):
    port = int((root/("port.txt" if generation == 1 else "port2.txt")).read_text())
    hellos = [json.loads(line) for line in lines(root/"ue-hello.jsonl")]
    require(len(hellos) == generation, "unexpected connection count")
    peers = [hello["ll125"].split("|")[1] for hello in hellos]
    require(all(peers) and len(set(peers)) == generation, "reused receiver handshake")
    hello = hellos[-1]
    require(hello["t"] == "client" and
            ("vg" not in hello if root.name == "legacy" else hello.get("vg") == 1),
            "wrong hello capabilities")
    sync = [list(map(int, row.split())) for row in lines(root/"ue-sync.txt")]
    if generation == 2:
        first = int((root/"port.txt").read_text())
        require(lines(root/"ue-closed.txt") == [f"1 {first} Blendity closed the connection"],
                "missing peer loss")
        require(first != port, "ambiguous reconnect port")
        require(any(p == first and n > 0 for p, n in sync), "missing initial sync_end")
    require(any(p == port and 0 < n <= count for p, n in sync), "missing applied sync_end")
    capabilities = []
    if hello["ll125"].startswith("1|"):
        capabilities.append("ll125")
    if 2 in hello.get("ac", {}).get("versions", []):
        capabilities.append("ac2")
    if hello.get("vg") == 1:
        capabilities.append("vg124")
    return dict(port=port, hello=hello, syncEnd=True, sync=sync,
                capabilities=capabilities, messages=count)


def wall_data(rows):
    """Parse a single saved wall checkpoint. Keep invalid captures as gaps."""
    def one(key):
        row, = [r for r in rows if r[0] == key]
        return row

    def guid(value):
        return re.fullmatch("[0-9a-fA-F]{32}", value) and int(value, 16) != 0

    header = one("step")
    step = int(header[1])
    if step == 4:
        require(header == ["step", "4", "offline", "0", "0"] and
                not any(r[0] == "transport" for r in rows), "offline transport")
    else:
        require(len(header) == 5 and header[2:4] == ["wall", "1"] and
                int(header[4]) > 0, "online transport")
    require(1 <= step <= 4, "wall step")
    rev = 1 if step < 3 else 3
    owner, = [r for r in rows if r[:2] == ["owner", "saved"]]
    _, _, actor, mesh, collision, pawn, *transform = owner
    require(list(map(float, transform)) == [0]*6 + [1]*3, "wall transform")
    require(collision in ("1", "3") and pawn == "2", "wall collision")
    _, actor_id, component, actor_uid, root_uid, ready, elements, slots, stamp = one("saved-root")
    require(guid(actor_id) and ready == "1" and elements == "66", "saved root")
    key = "v1/hub/asset/wall"
    digest = hashlib.md5(key.encode("ascii"), usedforsecurity=False).hexdigest()
    name = mesh.split("/")[-1].split(".")[0]
    require(name.lower() == f"sm_blendity_{digest}_{rev}" and
            mesh == f"/Game/Hub/{name}.{name}", "wall mesh revision")
    material = "/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"
    fields = stamp.split(":")
    require(int(slots) > 0 and len(fields) == int(slots)+4 and
            fields[:3] == [key, str(rev), f"wall{rev}"] and guid(fields[-1]) and
            all(m == material for m in fields[3:-1]), "wall asset metadata")
    actions = [" ".join(r[1:]) for r in rows if r[0] == "copy"]
    expected = {1: " copied. Disconnect previews and save the level to retain the new actor.",
                3: " refreshed. Save the level to retain the change."}
    require(actions == ([mesh + expected[step]] if step in expected else []), "wall action")
    _, local_uid, attached = one("saved-local")
    ids = [actor_uid, root_uid, local_uid]
    require(attached == "1" and len(set(ids)) == 3 and
            all(re.fullmatch("[1-9][0-9]*", i) for i in ids), "wall component identity")
    _, box, tag, y, registered, *local = one("manual")
    require(box == "HubLocalBox" and guid(tag) and float(y) == 12.5 and
            registered == "1" and list(map(float, local)) ==
            [0, 12.5, 0, 0, 0, 0, 1, 1, 1, 5, 5, 5], "manual wall box")
    boxes = [r for r in rows if r[:2] == ["box", "saved"]]
    require(len(boxes) == 66, "saved box count")
    parts = []
    for i, row in enumerate(boxes):
        level, col = divmod(i, 11)
        x = (col-5)*100 - (25 if rev == 3 and col == 0 else 0)
        require(row[2] == f"BlendityLink:{i+1}" and list(map(float, row[3:])) ==
                [0, x, 50+level*100, 25, 75, 75, 0, 0, 0], f"saved box {i+1}")
        parts.append(row[2].split(":")[1])
    return dict(parts=parts, firstXmm=float(boxes[0][4])*10, manualId=tag,
                manualCenterMm=float(y)*10, manualManaged=False, mesh=mesh, stamp=stamp,
                savedIdentity=[actor, actor_id, component, collision, slots],
                runtimeIds=ids, meshPath=f"unreal/{name}.uasset")


def archive_mesh(data, content, out, step):
    filename = Path(data["meshPath"]).name
    source = content/"Hub"/filename
    target = out/filename
    require(source.resolve() == source.absolute() and source.is_file() and
            source.stat().st_size > 0, "missing mesh package")
    if step in (1, 3):
        with source.open("rb") as src, target.open("xb") as dst:
            shutil.copyfileobj(src, dst)
    digest = hashlib.sha256(source.read_bytes()).hexdigest()
    require(digest == hashlib.sha256(target.read_bytes()).hexdigest(), "changed mesh package")
    data["meshSha256"] = digest


def editor_window(rows, generation, session):
    """Summarize editor attachment, never substitute it for a gameplay sync."""
    early = [r for r in rows if r[0].startswith("editor-")]
    if not early:
        return None
    attached = [r[1] for r in early if r[0] == "editor-attach" and r[-1] == "1"]
    detached = [r[1] for r in early if r[0] == "editor-detach" and r[-1] == "1"]
    callbacks = [r[2:] for r in early if r[0] == "editor-callback"]
    boundary = early.index(["editor-connect"]) if ["editor-connect"] in early else 0
    existing = [r[1] for r in early[:boundary] if r[0] == "editor-attach" and r[-1] == "1"]
    order = [r[0] for r in early]
    expected = (["editor-start"] + ["editor-attach"]*len(existing) + ["editor-connect"] +
                ["editor-callback"]*len(callbacks) + ["editor-detach"]*len(detached) + ["editor-end"])
    covered = (order == expected and early[0] == ["editor-start", str(generation), str(session["port"]), "1"] and
               early[-1] == ["editor-end", str(session["messages"]), str(len(attached))] and
               len(early) == 3 + len(callbacks) + 2*len(attached) and
               len(set(attached)) == len(attached) and attached == detached and
               all(len(r) == 5 and r[1] in attached for r in callbacks))
    return dict(attached=attached, beforeConnect=existing, callbacks=callbacks,
                complete=bool(covered and existing and existing == attached))


def alarm_route(rows):
    order = [r[0] for r in rows if r[0] in ("begin", "alarm", "target", "alarm-end", "end")]
    if order != ["begin", "alarm"] + ["target"]*24 + ["alarm-end", "end"]:
        return False
    route_y = (-2000, 0, 0, -2000, 500, -2000, 1000, -2000)
    for index, row in enumerate(r for r in rows if r[0] == "target"):
        if len(row) != 6 or [field[:2] for field in row[3:]] != ["X=", "Y=", "Z="]:
            return False
        try:
            if tuple(float(field[2:]) for field in row[3:]) != (0, route_y[index//3], 100):
                return False
        except ValueError:
            return False
    return True


def alarm_window(step, rows, prior_positive):
    def select(key):
        return [r for r in rows if r[0] == key]

    targets = select("target")
    callbacks = select("callback")
    disabled = step in (3, 6, 7)
    shape = ["0", "0", "0", "0", "1"] if disabled else ["1"]*5
    bindings = [r[1:] for r in select("binding") if r[1] == "200"]
    profiles = [r[1:6] for r in select("profile") if r[1] == "200"]
    ready = (prior_positive and not bindings and not profiles if disabled else
             bindings == [["200", "43", "0", "1"]] and
             profiles == [["200", "43", "trigger", "alarm", "1"]])
    # The group broadcasts during TickTestWorld, immediately before that
    # frame's target sample. Teardown events remain raw, outside the route.
    frame = None
    for row in rows:
        if row[0] == "alarm":
            frame = 1
        elif row[0] == "alarm-end":
            frame = None
        elif row[0] == "target" and frame is not None:
            frame += 1
        elif row[0] == "callback":
            if frame is None or row[1] != str(frame) or frame > 24:
                return False
            if row[2] in ("Enter", "Stay") and not 4 <= frame <= 9:
                return False
            if row[2] == "Exit" and not 10 <= frame <= 12:
                return False
    active = [r[1:3] for r in select("binding") if r[4] == "1"]
    return bool(ready and alarm_route(rows) and active == ([] if disabled else [["200", "43"]]) and
                select("alarm") == [["alarm", *shape]] and
                select("alarm-end") == [["alarm-end", "1"]] and
                len(select("begin")) == 1 and int(select("begin")[0][1]) > 0 and
                rows[-1] == ["end"] and len(select("end")) == 1 and not select("incomplete") and
                [int(r[1]) for r in targets] == list(range(1, 25)) and
                len({r[2] for r in targets}) == 1 and
                all(len(r) == 7 and r[2] in ("Enter", "Stay", "Exit", "Cancel") and
                    r[3:6] == ["200", targets[0][2], "43"] and 1 <= int(r[1]) <= 24
                    for r in callbacks))


def observations(case, step, rows, prior_positive=False):
    """Return measured fields only. Never promote a Visit sample to a callback."""
    def select(key):
        return [r for r in rows if r[0] == key]

    if case == "mixed":
        hit, = select("mixed")
        yield "mixed", dict(independentSolid=bool(int(hit[1])))
    if case == "controls" and step == 1:
        yield "mansion", dict(profiles=sorted([r[1:3] for r in select("profile")]))
        yield "gaps", dict(reason="No per-member label channel in baked groups")
    if case == "controls" and step >= 2:
        data = {}
        for owner, kind, response in (("20", "trigger", "1"), ("21", "primitive", "2"), ("22", "mesh", "2")):
            matches = [r for r in select("site") if r[1] == owner]
            shapes = [r for r in select("shape") if r[1] == owner]
            if len(matches) == len(shapes) == 1 and matches[0][5] == "1":
                hit, enabled, mode = matches[0][2:5]
                if enabled == "1" and (shapes[0][4] != "1" or mode != response):
                    yield "gaps", dict(reason="No valid pawn query at " + owner)
                    continue
                if hit == "1" and enabled == "1":
                    if (shapes[0][2] == "3") != (kind == "mesh"):
                        yield "gaps", dict(reason="Unexpected collider type at " + owner)
                        continue
                data[kind] = hit == enabled == "1"
            else:
                yield "gaps", dict(reason="Missing unique registered site " + owner)
        yield "toggles", data
    if select("begin"):
        callbacks = select("callback")
        # The editor receiver and this begun-play window have distinct lifetimes.
        # Report delegates even for incomplete windows, never claim sync silence.
        bound = [r for r in select("binding") if r[4] == "1"]
        complete = bool(select("end") and select("target") and bound)
        if case == "controls" and step == 1:
            complete = complete and sorted(r[1:5] for r in bound) == [
                ["100", "42", "0", "1"], ["101", "43", "0", "1"]]
            if not complete:
                yield "gaps", dict(reason="Gallery or Alarm missing its initial binding control")
        if case == "controls" and step >= 2:
            complete = alarm_window(step, rows, prior_positive)
            if not complete:
                yield "gaps", dict(reason="Unverified alarm binding, retirement or crossing")
        if callbacks or complete:
            yield "events", dict(events=[r[2] for r in callbacks], observed=complete)
    if case == "controls" and step >= 2 and not select("begin"):
        yield "gaps", dict(reason="Missing alarm gameplay window")
    if select("incomplete"):
        yield "gaps", dict(reason="Begun-play probe did not complete")
    if case == "legacy":
        yield "legacy", dict(traffic=int(rows[0][4]) > 0)
        yield "gaps", dict(reason="No instrumented legacy action consumer")
    if case == "effects":
        if select("camera"):
            yield "effects", dict(cameraMeasurements=[
                dict(frame=int(r[1]), blendWeight=float(r[2]), viewAtTarget=bool(int(r[3])))
                for r in select("camera")])
        yield "gaps", dict(reason="Camera weights only. Local render, audio, weather, water and navigation outcomes unverified")
    if case == "freight" and step == 2:
        yield "gaps", dict(reason="Untagged architecture crossing unverified. Pawn route lacks authored trigger effects")


def gameplay_window(case, step, rows, generation, session, previous):
    """Check the persistent alarm listener separately from the editor and route."""
    lines = [r for r in rows if r[0].startswith("game-")]
    require(lines and not any(r[0] == "game-failed" for r in lines), "missing gameplay window")
    require(step == 1 or (previous and previous["step"] == step-1), "broken gameplay lifetime")
    require(generation == (2 if step >= 7 else 1) and
            any(p == session["port"] and 0 < n <= session["messages"] for p, n in session["sync"]),
            "missing gameplay sync receipt")
    identity = previous["identity"] if previous else lines[0][4:6]
    require(len(identity) == 2 and all(int(v) > 0 for v in identity), "gameplay identity")
    frame = previous["frame"] if previous else 0
    current = 1 if step == 1 else previous["generation"]
    port = session["port"]
    count = session["messages"]
    opened = step != 1 and current == generation
    closed = False
    attached = ready = site = False
    group = "101" if step == 1 else "200"
    profile = "42" if case == "mixed" else "43"
    retired = step in (3, 6, 7)
    events, controls = [], []
    wire_count = 0
    completed_frame = previous["completed_frame"] if previous else 0
    receiver = previous["receiver"] if step == 7 else None
    wire_window = step in (1, 7)
    last_pump = None
    floor = previous["messages"] if previous else 0
    watched = step == 1 and lines[0][0] == "game-watch"
    if watched:
        markers = [n for p, n in session["sync"]]
        require(all(p == port and 0 < n <= count for p, n in session["sync"]) and
                markers == sorted(set(markers)), "stale initial gameplay sync")
    binding = activation = callback_frame = None
    for index, r in enumerate(lines):
        kind = r[0]
        if callback_frame is not None and kind != "game-event":
            # Receive advances the world within a pump. Only Tick advances
            # the sink frame, immediately before a pump or ready receipt.
            require(kind in ("game-wire", "game-pump", "game-ready") and
                    callback_frame == frame + int(kind != "game-wire"), "misordered gameplay callback")
            callback_frame = None
        if binding and receiver is None:
            require(kind in ("game-event", "game-wire"), "interrupted gameplay binding")
        if kind in ("game-open", "game-closed", "game-pump", "game-pending", "game-seal"):
            require(len(r) == 7 and r[4:6] == identity, "gameplay listener changed")
            require(r[6] == str(int(step != 1 or receiver is not None)), "lost gameplay binding")
        if kind == "game-watch":
            # Count zero brackets connection. Every subsequent witness pairs
            # with exactly one inactive apply, including any initial marker.
            require(watched and receiver is None and len(r) == 8 and
                    r[1:6] == ["1", str(wire_count + int(opened)), str(port), *identity] and
                    int(r[6]) > completed_frame and r[7] == lines[0][7] and
                    index + 1 < len(lines) and
                    ((index == 0 and lines[1][0] == "game-open") or
                     (opened and lines[index+1][0] == "game-wire" and lines[index+1][4:5] == ["0"])),
                    "missing or stale gameplay watch")
            completed_frame = int(r[6])
        elif kind == "game-bind":
            require(watched and opened and receiver is None and len(r) == 7 and
                    r[1:3] == ["1", str(wire_count+1)] and int(r[3]) > 0 and
                    r[4:] == [identity[1], group, profile], "wrong gameplay binding")
            binding = r[3]
        elif kind == "game-closed":
            require(step == 7 and not closed and not opened and last_pump is not None and
                    r[1:4] == ["1", str(previous["port"]), str(frame)], "gameplay closure")
            closed = True
        elif kind == "game-open":
            require(not opened and (step == 1 or (step == 7 and closed)) and
                    r[1:4] == [str(generation), str(port), str(frame)], "gameplay connection")
            current, opened, last_pump, floor = generation, True, None, 0
        elif kind == "game-wire":
            wire_count += 1
            require(wire_window and opened and not attached and len(r) == 7 and
                    r[1:3] == [str(generation), str(wire_count)] and r[5] == identity[1],
                    "missing or stale gameplay apply")
            sync_end = [port, wire_count] in session["sync"]
            require(r[3] == str(int(sync_end)), "gameplay sync marker")
            if sync_end and receiver is None:
                require(watched and r[4] == "0", "late gameplay activation")
            if r[4] != "0":
                if receiver is None:
                    require(not watched or binding == r[4], "missing gameplay binding")
                    activation = wire_count
                require(int(r[4]) > 0 and (receiver is None or receiver == r[4]),
                        "gameplay receiver replaced")
                require(int(r[6]) > completed_frame, "missing or repeated gameplay tick")
                completed_frame = int(r[6])
                receiver = r[4]
            else:
                require(receiver is None and binding is None and r[6] == "0" and
                        (not watched or lines[index-1][0] == "game-watch"), "missing receiver during sync")
        elif kind == "game-pending":
            frame += 1
            require(step in (1, 7) and opened and not wire_count and last_pump is None and
                    int(r[1]) == generation and int(r[3]) == frame, "late pending connection")
        elif kind == "game-pump":
            frame += 1
            require(not attached and (opened or (step == 7 and not closed)) and
                    int(r[1]) == current and int(r[3]) == frame, "missing gameplay tick")
            last_pump = int(r[2])
            if wire_window and opened:
                require(wire_count == last_pump, "unmonitored gameplay traffic")
            require(last_pump >= floor, "stale gameplay transport")
            floor = last_pump
        elif kind == "game-attach":
            require(not attached and opened and last_pump == count and
                    r[1:3] == [str(step), str(frame)] and int(r[3]) > 0 and r[4:] == identity[1:],
                    "incomplete gameplay apply")
            if wire_window:
                require(wire_count == count and r[3] == receiver, "missing gameplay receiver continuity")
            receiver = r[3]
            attached = True
        elif kind == "game-ready":
            frame += 1
            flags = ["0", "0", "-"] if retired else ["1", "1", profile]
            require(attached and not ready and len(r) == 8 and
                    r[1:7] == [str(step), group, *flags, str(frame)] and
                    (not previous or previous["actor"] == r[7]), "gameplay snapshot")
            require(not watched or r[7] == lines[0][7], "gameplay watch target changed")
            actor, ready = r[7], True
        elif kind == "game-event":
            require(not ready and len(r) == 7, "unbracketed gameplay callback")
            if watched:
                require(binding and callback_frame in (None, int(r[1])) and
                        r[2] in ("Enter", "Stay", "Exit", "Cancel") and
                        r[3:6] == [group, lines[0][7], profile], "stale gameplay callback")
                callback_frame = int(r[1])
            events.append(r[2])
        elif kind == "game-site":
            require(ready and not retired and not site and
                    r[1:3] == (["10", "2"] if step == 1 else ["20", "1"]), "wrong gameplay site")
            site = True
        elif kind == "game-control":
            require(site and ready and not retired and len(r) == 7 and r[3:6] == [group, actor, profile],
                    "wrong gameplay control target")
            controls.append((int(r[1])-frame, r[2]))
        elif kind == "game-seal":
            frame += 0 if retired else 6
            require(ready and index == len(lines)-1 and r[1:4] == [str(step), str(count), str(frame)],
                    "gameplay seal")
        else:
            raise RuntimeError("unknown gameplay record")
    require(lines[-1][0] == "game-seal", "missing gameplay seal")
    if not retired:
        require(len(controls) == 2 and controls[0][1] == "Enter" and controls[1][1] == "Exit" and
                1 <= controls[0][0] <= 3 and 4 <= controls[1][0] <= 6, "gameplay positive control")
    return dict(identity=identity, frame=frame, generation=generation, port=port,
                step=step, actor=actor, events=events, messages=count, receiver=receiver,
                completed_frame=completed_frame, watched=watched, activation=activation)


class Journal:
    def __init__(self, root, case):
        self.root = root
        self.case = case
        self.out = root/"unreal"
        self.offline = case == "offline"
        require(root.name == ("wall" if self.offline else case), "wrong case directory")
        self.out.mkdir(exist_ok=self.offline)
        if not self.offline:
            for name in ("ue-hello.jsonl", "ue-sync.txt", "ue-closed.txt", "ue-wait-close", "ue-step"):
                require(not (root/name).exists(), "stale transport file " + name)
        self.previous = None
        self.alarm_positive = False
        self.gameplay = None
        self.plan = None
        self.last = 3 if self.offline else 0

    def context(self, step):
        require(step == self.last+1, "skipped or repeated checkpoint")
        if self.case in ("mixed", "freight"):
            return self.case, self.root.resolve().as_posix(), 1
        plan = json.loads((self.root/"plan.json").read_text(encoding="utf-8-sig"))
        require(plan["case"] == self.root.name and (self.plan is None or self.plan == plan),
                "wrong or changed plan")
        self.plan = plan
        if self.offline:
            return "offline", "offline", 0
        second = step > {"controls": 6, "wall": 1}.get(self.case, 100)
        token = plan["reconnectedSession" if second else "session"]
        require(isinstance(token, str) and token and (not second or token != plan["session"]), "invalid session")
        return plan["phases"][step-1], token, 2 if second else 1

    def record(self, step, state, map_file=None):
        phase, token, generation = self.context(step)
        native = lines(self.root/"ue-native.txt")
        rows = [r.split() for r in native if r.strip()]
        require(rows[0][:4] == ["step", str(step), self.case, str(int(not self.offline))],
                "stale or wrong native observation")
        raw = self.out/f"{step}.raw"
        records = []
        session = None
        if not self.offline:
            session = transport(self.root, generation, int(rows[0][4]))
            stamp = f"transport {generation} {session['port']} {session['messages']}"
            require(state[-1] == stamp, "stale transport stamp")
            if self.previous and self.previous[0] == generation:
                changed = self.case in ("controls", "effects", "wall")
                require(session["messages"] >= self.previous[1] + int(changed),
                        "stale applied message count")
            if not self.previous or self.previous[0] != generation:
                window = editor_window(rows, generation, session)
                if window:
                    session["editorWindow"] = window
                if not window or not window["complete"] or window["callbacks"]:
                    records.append(("gaps", dict(reason="Review missing editor listener coverage or editor callbacks")))
            records.append(("sessions", session))
        if self.root.name == "wall":
            data = {}
            try:
                data = wall_data(rows)
                require(map_file is not None, "missing wall project path")
                archive_mesh(data, map_file.parent, self.out, step)
            except (RuntimeError, ValueError, IndexError, OSError) as exc:
                records.append(("gaps", dict(reason=f"Saved wall proof: {exc}")))
            if self.offline:
                data["networkConnected"] = bool(int(rows[0][3]))
            if step >= 3:
                archive = self.out/"Probe_wall.umap"
                if step == 3:
                    require(not archive.exists(), "stale map")
                    shutil.copyfile(map_file, archive)
                require(map_file.stat().st_size > 0, "empty saved map")
                digest = hashlib.sha256(map_file.read_bytes()).hexdigest()
                require(digest == hashlib.sha256(archive.read_bytes()).hexdigest(), "map changed")
                if self.offline:
                    before = json.loads((self.out/"3.raw").read_text(encoding="utf8"))
                    require(before["pid"] != os.getpid() and before["plan"] == self.plan and
                            before["mapSha256"] == digest, "wrong offline process, plan or map")
                data.update(savedPath=archive.relative_to(self.root).as_posix(), savedSha256=digest)
            records.append(("wall", data))
            if "manualId" not in data or len(data.get("parts", [])) != 66:
                records.append(("gaps", dict(reason="Incomplete saved wall or manual component")))
        records.extend(observations(self.case, step, rows, self.alarm_positive))
        if self.case == "controls" or (self.case == "mixed" and step == 1):
            try:
                self.gameplay = gameplay_window(self.case, step, rows, generation, session, self.gameplay)
            except (RuntimeError, IndexError, ValueError) as error:
                self.gameplay = None
                records.append(("gaps", dict(reason="Gameplay listener unavailable - " + str(error))))
            else:
                if step in (1, 7):
                    data = next((data for topic, data in records if topic == "events"), None)
                    if data is None:
                        data = {}
                        records.append(("events", data))
                    if self.gameplay["watched"]:
                        session["gameplayWindow"] = dict(
                            watchedBeforeConnect=True, alarmFirstBound=self.gameplay["activation"],
                            syncEnds=[n for p, n in session["sync"] if p == session["port"]])
                    data.update(syncObserved=True, syncEvents=self.gameplay["events"])
                if self.gameplay["events"]:
                    records.append(("gaps", dict(reason="Unexpected gameplay callback during apply")))
        elif step == 1 or (self.case == "wall" and step == 2):
            records.append(("gaps", dict(reason="No monitored gameplay alarm receiver during sync")))
        with raw.open("x", encoding="utf8") as stream:
            json.dump(dict(native=native, state=state, session=session, plan=self.plan,
                           meshSha256=data.get("meshSha256") if self.root.name == "wall" else None,
                           mapSha256=digest if self.root.name == "wall" and step >= 3 else None,
                           pid=os.getpid(), tick=step), stream)
        for topic, data in records:
            row = dict(engine="unreal", case=self.root.name, phase=phase, tick=step,
                       session=token, generation=generation, pid=os.getpid(),
                       raw=raw.relative_to(self.root).as_posix(), data=data)
            with (self.out/(topic+".jsonl")).open("a", encoding="utf8") as stream:
                stream.write(json.dumps(row, allow_nan=False)+"\n")
        if session:
            self.previous = generation, session["messages"]
        if self.case == "controls" and step == 2:
            edges = [int(r[1]) for r in rows if r[0] == "callback"]
            self.alarm_positive = (any(topic == "events" and data["observed"] and
                                       data["events"] == ["Enter", "Exit"] for topic, data in records)
                                   and 4 <= edges[0] <= 9 and 10 <= edges[1] <= 12)
        self.last = step
        return token
