# SPDX-License-Identifier: GPL-2.0-or-later
"""Read disposable volume captures. Never repair or mutate a capture."""
import hashlib
import json
import math
import re

import check
from check import exact, require
import test_unreal_walk as unreal

PHASES = {
    "mixed": ["mixed"] * 6, "freight": ["freight"] * 2,
    "controls": ["mansion", "enabled", "triggerOff", "primitiveOff", "meshOff",
                 "disabled", "disabledReconnect", "restored"],
    "wall": ["before", "reconnected", "refreshed"],
    "legacy": ["legacy"], "effects": ["effects", "changed"],
}
REJOIN = {"wall": 2, "controls": 7}
ERRORS = (ValueError, KeyError, TypeError, OSError, RecursionError, OverflowError, IndexError)


def decode(text):
    value = json.loads(text, object_pairs_hook=check.baseline.unique)
    json.dumps(value, allow_nan=False)
    return value


def artifact(root, name):
    require(isinstance(name, str) and all(part.rstrip(" .") == part and part for part in name.split("/"))
            and ":" not in name and "\\" not in name, f"unsafe path {name}")
    path = root / name
    require(path.resolve() == path.absolute() and path.is_file(), f"missing or linked {path}")
    return path


class Evidence:
    def __init__(self, run):
        self.run = run.resolve()
        self.hashes = {}
        self.fields = {}

    def read(self, folder, name):
        path = artifact(folder, name)
        key = path.relative_to(self.run).as_posix()
        content = path.read_bytes()
        require(content.strip(), f"empty {key}")
        digest = hashlib.sha256(content).hexdigest()
        exact(digest, self.hashes.setdefault(key, digest), f"changed {key}")
        return content

    def text(self, folder, name):
        return self.read(folder, name).decode("utf-8-sig")

    def record(self, folder, name):
        return decode(self.text(folder, name))


def session_plan(evidence, case, engine, mixed):
    if case in ("mixed", "freight"):
        folder = evidence.run / case
        session = folder.as_posix()
        exact(evidence.record(evidence.run, f"{engine}.{case}.json")["session"], session, case)
        port = int(evidence.text(folder, "port.txt"))
        require(0 < port <= 65535, "port")
        return folder, {1: session}, {1: port}
    folder = evidence.run / "supplement" / case
    plan = evidence.record(folder, "plan.json")
    for field in ("revision", "binary"):
        exact(plan[field], mixed[field], field)
    exact(plan["case"], case, "plan case")
    exact(plan["phases"], PHASES[case], "plan phases")
    sessions = {1: plan["session"]}
    ports = {1: int(evidence.text(folder, "port.txt"))}
    if case in REJOIN:
        sessions[2] = plan["reconnectedSession"]
        ports[2] = int(evidence.text(folder, "port2.txt"))
        require(ports[1] != ports[2] and sessions[1] != sessions[2], "reused connection")
        exact(evidence.text(folder, engine + ".closed").strip(), sessions[1], "closure")
    for token in sessions.values():
        require(re.fullmatch("[0-9a-f]+", token), "session token")
    require(all(0 < n <= 65535 for n in ports.values()), "port")
    for tick in range(1, len(PHASES[case])+1):
        generation = 2 if tick >= REJOIN.get(case, 99) else 1
        exact(evidence.text(folder, f"{engine}-{tick}.ok").strip(), sessions[generation], "ack")
    if case == "wall":
        sessions[0] = "offline"
    return folder, sessions, ports


class Case:
    def __init__(self, evidence, engine, case, mixed):
        self.evidence, self.engine, self.case = evidence, engine, case
        self.folder, self.sessions, self.ports = session_plan(evidence, case, engine, mixed)
        self.pids = {}
        self.rows = {}

    def load(self, topic):
        name = f"{self.engine}/{topic}.jsonl"
        rows = {}
        allowed = {"mansion": {1}, "mixed": set(range(1, 7)), "toggles": set(range(2, 9)),
                   "cells": {1}, "wall": {1, 2, 3, 4}, "legacy": {1}, "effects": {1, 2}}
        for line in self.evidence.text(self.folder, name).splitlines():
            row = decode(line)
            tick = row["tick"]
            offline = self.case == "wall" and tick == 4
            require(type(tick) is int and max(rows, default=0) < tick and
                    (offline or tick <= len(PHASES[self.case])), "duplicate or invalid tick")
            require(topic not in allowed or tick in allowed[topic], f"unexpected {topic} tick")
            generation = 0 if offline else 2 if tick >= REJOIN.get(self.case, 99) else 1
            phase = "offline" if offline else PHASES[self.case][tick-1]
            for key, expected in dict(engine=self.engine, case=self.case, phase=phase,
                                      generation=generation, session=self.sessions[generation]).items():
                exact(row[key], expected, key)
            pid = row["pid"]
            require(type(pid) is int and pid > 0, "pid")
            exact(pid, self.pids.setdefault(offline, pid), "changed PID")
            require(len(set(self.pids.values())) == len(self.pids), "offline process reused")
            raw = row["raw"]
            require(isinstance(raw, str) and raw.startswith(self.engine + "/")
                    and not raw.rstrip(" .").lower().endswith(".jsonl"), "raw path")
            self.evidence.read(self.folder, raw)
            require(isinstance(row["data"], dict), "data")
            data = row["data"]
            require(not ({"gap", "reason"} & data.keys()), "unsupported evidence")
            if self.engine == "blender":
                require(not data.keys() & {"water", "weather", "navigation", "restoredEvents",
                                          "cellEvents", "walks", "support", "rays"}, "Blender gameplay")
                if topic == "events" and "events" in data:
                    exact(data["events"], [], "Blender gameplay events")
            if topic == "events" and ("syncObserved" in data or "syncEvents" in data):
                exact(data["syncObserved"], True, "unobserved sync")
                exact(data["syncEvents"], [], "unexpected sync events")
            rows[tick] = data
            prefix = self.folder.relative_to(self.evidence.run).as_posix()
            self.evidence.fields[f"{self.engine}/{self.case}/{topic}/{tick}"] = [
                f"{prefix}/{name}", f"{prefix}/{raw}"]
        self.rows[topic] = rows
        return rows

    def get(self, topic, tick):
        rows = self.rows[topic] if topic in self.rows else self.load(topic)
        require(tick in rows, f"missing {topic} tick {tick}")
        return rows[tick]

    def transport(self):
        rows = self.load("sessions")
        for tick in (1, REJOIN.get(self.case, 1)):
            require(tick in rows, f"missing handshake {tick}")
        for tick, data in rows.items():
            require(self.case != "wall" or tick != 4, "offline handshake")
            generation = 2 if tick >= REJOIN.get(self.case, 99) else 1
            exact(data["port"], self.ports[generation], "peer port")
            exact(data["syncEnd"], True, "sync end")
            caps = data["capabilities"]
            require(isinstance(caps, list) and caps and all(isinstance(c, str) for c in caps),
                    "capabilities")
            require(not {"vg1", "vg"} & {c.lower() for c in caps}, "unnormalized VG1 capability")
            exact("vg124" in caps, self.case != "legacy", "volume capability")
            require(all(c.strip() == c and c and (c.lower() != "vg124" or c == "vg124")
                        for c in caps), "invalid capabilities")


def tracks(evidence, folder, engine):
    if engine == "unreal":
        error = unreal.flat_error(evidence.text(folder, "unreal-flat.txt"))
        require(not error, str(error))
        return unreal.traces(evidence.text(folder, "unreal-track.txt"), range(8)), 2
    routes = {index: [] for index in range(8)}
    if engine == "godot":
        rows = evidence.record(folder, "godot-track.json")
        directions = ["up", "down"]
    else:
        lines = evidence.text(folder, "unity-walks.txt").splitlines()
        rows = ((int(i), d, int(t), p) for i, d, t, p in (s.split(maxsplit=3) for s in lines))
        directions = ["1", "-1"]
    previous = 0
    for stair, direction, tick, point in rows:
        require(type(stair) is int and isinstance(point, str), "trace row")
        index = 2*stair + directions.index(direction)
        require(previous <= index < 8, "trace order")
        previous = index
        exact(tick, len(routes[index])+1, "trace tick")
        xyz = tuple(map(float, point.strip("()").split(",")))
        require(len(xyz) == 3 and all(map(math.isfinite, xyz)), "trace position")
        routes[index].append(xyz)
    return routes, 1


def walks(evidence, engine):
    if engine == "blender":
        require(not (evidence.run / "blender.walks.json").exists(), "Blender walks")
        return []
    folder = evidence.run / "northlight"
    summary = evidence.record(evidence.run, engine + ".walks.json")
    check.check_walks(summary, True)
    exact(summary, evidence.record(folder, engine + "-walks.json"), "native walks")
    routes, axis = tracks(evidence, folder, engine)
    for i, row in enumerate(summary):
        points = routes[i]
        exact(len(points), row["ticks"], "trace duration")
        rise = points[-1][axis] - points[0][axis]
        require(rise < 0 if i % 2 else rise > 0, "trace rise")
    return summary
