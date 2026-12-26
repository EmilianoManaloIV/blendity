# SPDX-License-Identifier: GPL-2.0-or-later
"""Post-run checks against the native transport files, independent of syncEnd."""
from collections import Counter
import re
import runpy

from check import ROOT, exact, require
from journal_inputs import PHASES, REJOIN, decode

Stream = runpy.run_path(str(ROOT/"bridges/blender/blendity_livelink/stream.py"))["Stream"]


class BlenderWire:
    """One connection. Never feed a later byte into an earlier checkpoint."""

    def __init__(self, wire, sync):
        self.wire = wire
        self.decoder = Stream()
        self.sync = sync
        self.counts = Counter()
        self.offset = 0

    def advance(self, end):
        require(type(end) is int and 0 < end <= len(self.wire) and end >= self.offset,
                "wire byte boundary")
        self.decoder.feed(self.wire[self.offset:end])
        for message, _ in self.decoder.messages():
            kind = message["t"]
            require(self.counts or kind == "hello", "wire must start with hello")
            self.sync.accept(message)
            self.counts[kind] += 1
        self.offset = end
        require(not self.decoder.pending_bytes(), "partial Blender frame")
        require(self.sync.complete and self.sync.owners and
                self.counts["sync"] == self.counts["sync_end"] > 0, "incomplete Blender sync")

    def check(self, data):
        self.advance(data["bytes"])
        exact(data["counts"], dict(self.counts), "Blender applied message counts")
        exact(data["syncedOwners"], sorted(self.sync.owners), "Blender synchronized owners")

    def finish(self):
        exact(self.offset, len(self.wire), "unaccounted Blender bytes")


def checkpoints(peer):
    rows = peer.rows["sessions"]
    exact(list(rows), list(range(1, len(PHASES[peer.case])+1)), "missing online checkpoint")
    for tick, data in rows.items():
        generation = 2 if tick >= REJOIN.get(peer.case, 99) else 1
        key = f"{peer.engine}/{peer.case}/sessions/{tick}"
        name = peer.evidence.fields[key][1]
        filename = f"blender/{tick}.raw.json" if peer.engine == "blender" else f"unreal/{tick}.raw"
        prefix = peer.folder.relative_to(peer.evidence.run).as_posix()
        exact(name, f"{prefix}/{filename}", "session sidecar path")
        raw = peer.evidence.record(peer.folder, filename)
        exact(raw["tick"], tick, "raw tick")
        exact(raw["pid"], peer.pids[False], "raw receiver PID")
        yield generation, tick, data, raw


def blender(peer, sync_type):
    replay = None
    previous = None
    for generation, tick, data, raw in checkpoints(peer):
        name = "blender.wire" if generation == 1 else "blender-2.wire"
        if generation != previous:
            if replay:
                replay.finish()
            replay = BlenderWire(peer.evidence.read(peer.folder, name), sync_type())
            hello = peer.evidence.record(peer.folder, f"blender/{generation}.hello")
            previous = generation
        exact(raw["transport"], data, "Blender receipt")
        for key, value in dict(engine="blender", case=peer.case, generation=generation,
                               session=peer.sessions[generation], phase=PHASES[peer.case][tick-1],
                               raw=f"blender/{tick}.raw.json").items():
            exact(raw[key], value, "Blender " + key)
        exact(data["wire"], name, "Blender generation wire")
        exact(data["offer"], hello, "Blender offer")
        exact(data["capabilities"], hello["caps"] + (["vg124"] if "vg" in hello else []),
              "Blender capabilities")
        # Overlay-only Mixed ticks may legitimately have no network traffic.
        if peer.case in ("controls", "effects", "wall"):
            require(data["bytes"] > replay.offset, "Blender stale byte count")
        replay.check(data)
        if peer.case == "legacy":
            require(not replay.counts["vg1"], "legacy Blender received VG1")
    replay.finish()


def unreal_sync(peer):
    """The append-only sync log spans connections. Messages reset on connect."""
    folder, evidence = peer.folder, peer.evidence
    first = peer.ports[1]
    if 2 in peer.ports:
        exact(evidence.text(folder, "ue-closed.txt").splitlines(),
              [f"1 {first} Blendity closed the connection"], "Unreal socket loss")
    else:
        require(not (folder/"ue-closed.txt").exists(), "unexpected Unreal socket loss")
    result = []
    for line in evidence.text(folder, "ue-sync.txt").splitlines():
        require(re.fullmatch(r"[1-9][0-9]* [1-9][0-9]*", line), "invalid Unreal sync row")
        port, count = map(int, line.split())
        require(port in peer.ports.values() and count > 0, "Unreal sync port or count")
        if not result:
            exact(port, first, "missing first Unreal sync")
        elif result[-1][0] == port:
            require(result[-1][1] < count, "Unreal sync order")
        else:
            require(port != first, "regressed Unreal generation")
        result.append([port, count])
    return result


def native_stamps(raw, step, stamp, count):
    native, state = raw["native"], raw["state"]
    for rows in (native, state):
        require(isinstance(rows, list) and rows and all(
            isinstance(line, str) and line.splitlines() == [line] for line in rows),
            "Unreal native lines")
    exact(native[0], step, "Unreal native step")
    exact(state[-1], stamp, "Unreal transport stamp")
    require(re.fullmatch(f"{count} [0-9]+", state[0]), "Unreal state message count")
    for line in native[1:] + state[1:-1]:
        require(not re.match(r"\s*(?:step|transport|[0-9]+)\b", line), "extra Unreal stamp")


def unreal(peer):
    log = unreal_sync(peer)
    hellos = [decode(line) for line in peer.evidence.text(peer.folder, "ue-hello.jsonl").splitlines()]
    identities = set()
    for hello in hellos:
        match = re.fullmatch(r"1\|([^|\s]+)\|ready\|[^|]*", hello["ll125"])
        require(match and match[1] not in identities, "Unreal peer identity")
        identities.add(match[1])
    plan = None
    if peer.case not in ("mixed", "freight"):
        plan = peer.evidence.record(peer.folder, "plan.json")
    position = 0
    previous = None
    for generation, tick, data, raw in checkpoints(peer):
        port = peer.ports[generation]
        count = data["messages"]
        require(type(count) is int and count > 0, "Unreal messages")
        hello = hellos[generation-1]
        exact(data["hello"], hello, "Unreal hello")
        caps = ["ll125"]
        if "ac" in hello and 2 in hello["ac"]["versions"]:
            caps.append("ac2")
        if "vg" in hello:
            caps.append("vg124")
        exact(data["capabilities"], caps, "Unreal capabilities")
        exact(raw["plan"], plan, "Unreal plan")
        exact(raw["session"], data, "Unreal receipt")
        native_stamps(raw, f"step {tick} {peer.case} 1 {count}",
                      f"transport {generation} {port} {count}", count)
        if previous and previous[0] == generation:
            changed = peer.case in ("controls", "effects", "wall")
            require(count >= previous[1] + int(changed), "Unreal stale count")
        previous = generation, count
        while position < len(log) and log[position][0] == port and log[position][1] <= count:
            position += 1
        require(position and log[position-1][0] == port, "missing applied Unreal sync")
        exact(data["sync"], log[:position], "Unreal cumulative sync")
    exact(position, len(log), "unaccounted Unreal sync")
