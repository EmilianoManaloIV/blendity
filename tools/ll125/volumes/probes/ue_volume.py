# SPDX-License-Identifier: GPL-2.0-or-later
"""Disposable Unreal volume observations. Also loaded by the CPU stager."""
import hashlib
import json
import os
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
        ('#include "Editor.h"', '#include "Editor.h"\n#include "Misc/FileHelper.h"'),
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
    saved = [r for r in rows if r[:2] == ["owner", "saved"]]
    manual = [r for r in rows if r[0] == "manual"]
    boxes = [r for r in rows if r[:2] == ["box", "saved"] and r[2].startswith("BlendityLink:")]
    data = {}
    if len(saved) == 1 and saved[0][4] in ("1", "3") and saved[0][5] == "2":
        data["parts"] = [r[2].split(":")[1] for r in boxes]
        first = [float(r[4])*10 for r in boxes if r[2] == "BlendityLink:1"]
        if len(first) == 1:
            data["firstXmm"] = first[0]
        if len(manual) == 1:
            _, name, tag, y, registered, *_ = manual[0]
            if name == "HubLocalBox" and len(tag) == 32 and registered == "1":
                data.update(manualId=tag, manualCenterMm=float(y)*10, manualManaged=False)
    return data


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
    if step == 1 or (case, step) in (("wall", 2), ("controls", 7)):
        yield "gaps", dict(reason="Editor listeners cannot establish begun-play sync callbacks")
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
            data = wall_data(rows)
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
            if step == 3 and any("refused" in r.lower() for r in native):
                records.append(("gaps", dict(reason="Native copy refused saved owner refresh")))
        records.extend(observations(self.case, step, rows, self.alarm_positive))
        with raw.open("x", encoding="utf8") as stream:
            json.dump(dict(native=native, state=state, session=session, plan=self.plan,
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
