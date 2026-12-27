# SPDX-License-Identifier: GPL-2.0-or-later
"""One listening socket per native lane. Never synthesize receiver traffic."""
import asyncio
import hashlib
import json

HOST = "127.0.0.1"


def require(ok, message):
    if not ok:
        raise ValueError(message)


class Peer:
    def __init__(self, name, upstream, log):
        self.name, self.upstream, self.log = name, upstream, log
        self.allowed = self.connected = 0
        self.active = self.synced = self.closing = False
        self.error = None
        self.clean = False
        self.deleted = []
        self.scenes = []
        self.gate = asyncio.Event()
        self.gate.set()
        self.blocked = asyncio.Event()
        self.tasks = {}

    async def start(self):
        self.server = await asyncio.start_server(self.accept, HOST, 0)
        self.port = self.server.sockets[0].getsockname()[1]

    def accept(self, reader, writer):
        task = asyncio.create_task(self.handle(reader, writer))
        self.tasks[task] = writer
        task.add_done_callback(self.tasks.pop)

    async def stop(self):
        self.closing = True
        self.server.close()
        # Python 3.12+ waits for accepted sockets too. Close even a pending
        # handler whose coroutine has never entered its finally block.
        tasks = self.tasks.copy()
        for task, writer in tasks.items():
            writer.close()
            task.cancel()
        async with asyncio.timeout(3):
            await asyncio.gather(*tasks, return_exceptions=True)
            await self.server.wait_closed()

    async def handle(self, reader, writer):
        upstream = None
        pumps = []
        owns = False
        try:
            # A new accept may be dispatched before the prior read observes FIN.
            if self.active and self.connected < self.allowed:
                async with asyncio.timeout(3):
                    while self.active:
                        await asyncio.sleep(.01)
            require(not self.active and self.connected < self.allowed and not self.closing,
                    "unscheduled connection")
            owns = self.active = True
            self.synced = False
            self.connected += 1
            line = await asyncio.wait_for(reader.readline(), 10)
            hello = json.loads(line)
            require(hello["t"] == "client" and hello["app"].split()[0].lower() == self.name,
                    "wrong native client")
            require(hello.get("bridge") == "1.2.6", "unexpected candidate bridge version")
            self.log("connect", self.name, self.connected, hello["app"], hello.get("bridge"))
            source, upstream = await asyncio.open_connection(HOST, self.upstream, limit=4 << 20)
            upstream.write(line)
            await upstream.drain()
            pumps = [asyncio.create_task(self.forward(source, writer)),
                     asyncio.create_task(self.reverse(reader, upstream))]
            done, _ = await asyncio.wait(pumps, return_when=asyncio.FIRST_COMPLETED)
            for task in done:
                task.result()
        except (ConnectionError, asyncio.IncompleteReadError) as exc:
            if not self.expected_end():
                self.error = repr(exc)
        except Exception as exc:
            self.error = repr(exc)
        finally:
            for task in pumps:
                task.cancel()
            writer.close()
            if upstream:
                upstream.close()
            if owns:
                self.active = False
                self.log("disconnect", self.name, self.connected)
                if not self.expected_end():
                    self.error = self.error or "unexpected disconnect"
            await asyncio.gather(*pumps, return_exceptions=True)

    def expected_end(self):
        return self.closing or self.allowed > self.connected or (self.clean and self.synced)

    async def reverse(self, reader, writer):
        while data := await reader.read(65536):
            writer.write(data)
            await writer.drain()

    async def forward(self, reader, writer):
        while line := await reader.readline():
            require(line.endswith(b"\n"), "partial frame")
            msg = json.loads(line)
            length = msg.get("bin", 0)
            require(type(length) is int and 0 <= length <= 512 << 20, "attachment length")
            if not self.gate.is_set():
                self.log("held", self.name, msg["t"])
                self.blocked.set()
                await self.gate.wait()
            writer.write(line)
            while length:
                data = await reader.readexactly(min(length, 65536))
                writer.write(data)
                await writer.drain()
                length -= len(data)
            await writer.drain()
            if self.name == "unreal" and msg["t"] == "ll125":
                self.scenes.append((self.connected, hashlib.sha256(msg["scene"].encode("utf8")).hexdigest()))
            if msg["t"] == "sync_end":
                self.synced = True
                self.log("sync", self.name, self.connected)
            if msg["t"] == "delete":
                self.deleted.append(msg["id"])
                self.log("delete", self.name, msg["id"])

    def check(self):
        require(self.error is None, f"{self.name}: {self.error}")

    def barrier(self, deleted=False):
        self.check()
        require(self.connected == self.allowed and self.active and self.synced,
                f"{self.name} missing active synchronized connection")
        require(self.deleted == ([12] if deleted else []), f"{self.name} deletes {self.deleted}")
