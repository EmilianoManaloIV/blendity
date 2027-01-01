# SPDX-License-Identifier: GPL-2.0-or-later
"""One-scene loopback relay for four real Live Link clients. Never emits applied evidence."""
import argparse
import asyncio
import json
import hashlib
from pathlib import Path
import time

from verify import APPS, SCENES, label, require, unique

HOST = "127.0.0.1"
STEPS = "initial changed down isolated up rejoined deleted end".split()
BASELINE_BRIDGE = "1.2.5"
CANDIDATE_BRIDGE = "1.2.7"


def now():
    return time.time_ns() // 1_000_000


def offer(line, bridge_version=BASELINE_BRIDGE):
    require(line.endswith(b"\n") and len(line) <= 512, "invalid hello length")
    hello = json.loads(line, object_pairs_hook=unique)
    require(bridge_version in (BASELINE_BRIDGE, CANDIDATE_BRIDGE)
            and hello["t"] == "client" and hello["bridge"] == bridge_version, "wrong client")
    app = hello["app"].split()[0].lower()
    version, peer, status, features = hello["ll125"].split("|")
    require(app in APPS and version == "1" and status == "ready" and
            "lights=1" in features.split(","), "expected ready lighting receiver")
    return app, peer


class Relay:
    def __init__(self, folder, port, drop, limit=512 << 20, *, bridge_version=BASELINE_BRIDGE):
        folder.mkdir()
        self.folder, self.port, self.drop = folder, port, drop
        self.bridge_version = bridge_version
        self.remaining = limit
        self.active = {}
        self.history = {app: [] for app in APPS}
        self.ms = {}
        self.error = ""
        self.tasks = set()

    def accept(self, reader, writer):
        task = asyncio.create_task(self.client(reader, writer))
        self.tasks.add(task)
        task.add_done_callback(self.tasks.discard)

    async def client(self, reader, writer):
        app = upstream = None
        try:
            line = await asyncio.wait_for(reader.readline(), 10)
            name, peer = offer(line, self.bridge_version)
            history = self.history[name]
            if name in self.active or (history and
                    (name != self.drop or "up" not in self.ms or len(history) != 1)):
                raise ValueError(f"unexpected connection {name}")
            app = name
            self.active[app] = asyncio.current_task()
            prefix = self.folder / f"{app}-{len(history)}"
            with prefix.with_suffix(".client").open("xb") as out:
                out.write(line)
            incoming, upstream = await asyncio.open_connection(HOST, self.port, limit=4 << 20)
            upstream.write(line)
            await upstream.drain()
            record = dict(peer=peer, connected=now(), frames=0, sync=False, transforms=0, deletes=0)
            history.append(record)
            with (prefix.with_suffix(".bin").open("xb") as raw,
                  prefix.with_suffix(".returns").open("xb") as replies):
                pumps = [asyncio.create_task(self.forward(incoming, writer, raw, record)),
                         asyncio.create_task(self.reverse(reader, upstream, replies))]
                try:
                    done, _ = await asyncio.wait(pumps, return_when=asyncio.FIRST_COMPLETED)
                    for task in done:
                        task.result()
                    raise ValueError("unexpected EOF")
                finally:
                    for task in pumps:
                        task.cancel()
                    await asyncio.gather(*pumps, return_exceptions=True)
        except Exception as exc:
            self.error = f"{app}: {type(exc).__name__} {exc}"
            print(self.error, flush=True)
        finally:
            if upstream:
                upstream.close()
            writer.close()
            if app:
                self.active.pop(app)

    async def reverse(self, reader, upstream, replies):
        while data := await reader.read(65536):
            require(len(data) <= self.remaining, "return capture quota exceeded")
            self.remaining -= len(data)
            replies.write(data)
            upstream.write(data)
            await upstream.drain()

    async def forward(self, incoming, writer, raw, record):
        checksum = hashlib.sha256()
        while line := await incoming.readline():
            require(line.endswith(b"\n"), "partial frame")
            msg = json.loads(line)
            length = msg.get("bin", 0)
            require(type(length) is int and 0 <= length <= self.remaining - len(line),
                    "invalid attachment or capture quota exceeded")
            self.remaining -= len(line) + length
            kind = msg["t"]
            if kind == "ll125":
                require("session" not in record and msg["ready"] is True and
                        msg["v"] == 1 and msg["peer"] == record["peer"], "invalid binding")
                record.update(session=label(msg, "session"), scene=label(msg, "scene"))
            elif kind.startswith("ll125_"):
                require("session" in record and all(msg[k] == record[k] for k in
                        ("peer", "scene", "session")), "misrouted feature")
            checksum.update(line)
            raw.write(line)
            writer.write(line)
            while length:
                data = await incoming.readexactly(min(length, 65536))
                checksum.update(data)
                raw.write(data)
                writer.write(data)
                await writer.drain()
                length -= len(data)
            await writer.drain()
            record["frames"] += 1
            record["sha256"] = checksum.hexdigest()
            if kind == "transform":
                record["transforms"] += 1
            if kind == "delete":
                record["deletes"] += 1
            if kind == "sync_end":
                record["sync"] = True

    async def advance(self):
        require(not self.error, self.error)
        stage = STEPS[len(self.ms)]
        expected = set(APPS)
        if stage in ("isolated", "up"):
            expected.remove(self.drop)
        require(set(self.active) == expected, "waiting for expected receivers")
        for app in expected:
            history = self.history[app]
            require(history and history[-1]["sync"] and "session" in history[-1],
                    f"waiting for {app} sync and binding")
        records = [r for group in self.history.values() for r in group]
        require(len({r["scene"] for r in records}) == 1, "mixed scene bindings")
        require(len({r["session"] for r in records}) == len(records), "reused session")
        stamp = now()
        require(stamp > max(self.ms.values(), default=0), "clock did not advance")
        if stage == "down":
            task = self.active[self.drop]
            task.cancel()
            await asyncio.gather(task, return_exceptions=True)
        self.ms[stage] = stamp
        with (self.folder / (stage + ".json")).open("x", encoding="utf8") as out:
            json.dump(dict(ms=self.ms, drop=self.drop, connections=self.history), out, indent=2)

    async def close(self):
        tasks = list(self.tasks)
        for task in tasks:
            task.cancel()
        await asyncio.gather(*tasks, return_exceptions=True)


async def run(args):
    require(0 < args.sender < 65536 and args.listen != args.sender, "invalid sender port")
    relay = Relay(args.output / args.scene, args.sender, args.drop, bridge_version=args.bridge_version)
    server = await asyncio.start_server(relay.accept, HOST, args.listen, limit=512)
    try:
        async with server:
            print("Connect all four to", server.sockets[0].getsockname(), flush=True)
            for stage in STEPS:
                while True:
                    await asyncio.to_thread(input, f"Enter to mark {stage} > ")
                    if relay.error:
                        raise RuntimeError(relay.error)
                    try:
                        await relay.advance()
                        break
                    except ValueError as exc:
                        print(exc)
    finally:
        await relay.close()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("scene", choices=SCENES)
    parser.add_argument("sender", type=int)
    parser.add_argument("--listen", type=int, default=0)
    parser.add_argument("--drop", choices=APPS, default="unity")
    parser.add_argument("--bridge-version", choices=(BASELINE_BRIDGE, CANDIDATE_BRIDGE),
                        default=BASELINE_BRIDGE)
    asyncio.run(run(parser.parse_args()))
