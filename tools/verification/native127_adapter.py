# SPDX-License-Identifier: GPL-2.0-or-later
"""Hub-only adapter for budgets127_driver. Requires a supervised, isolated Windows desktop."""
import argparse
from contextlib import contextmanager
import importlib
import json
import os
from pathlib import Path
import platform
import subprocess
import sys
import time
from typing import NamedTuple

import budgets127_driver as driver
import native127_sender as sender
from native127_wire import Relay

HERE = Path(__file__).resolve().parent


def machine():
    command = """
$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [Text.Encoding]::UTF8
$cpu = ((Get-CimInstance Win32_Processor).Name -join ", ").Trim()
$ram = (Get-CimInstance Win32_ComputerSystem).TotalPhysicalMemory
$gpu = Get-CimInstance Win32_VideoController | Sort-Object Name
@{hardware="$env:COMPUTERNAME / $cpu / $ram / $($gpu.Name -join ', ')"
  driver=($gpu.DriverVersion -join ', ')} | ConvertTo-Json -Compress
"""
    data = json.loads(subprocess.check_output(["powershell.exe", "-NoProfile", "-NonInteractive",
                                              "-Command", command], timeout=20).decode("utf-8-sig"))
    return dict(data, os=platform.platform())


def remaining(deadline, limit):
    # Leave room for normal receiver and sender shutdown.
    seconds = (deadline - time.monotonic_ns()) / 1e9 - 60
    if seconds <= 0:
        raise TimeoutError("native slot closing")
    return min(limit, seconds)


class SenderPin(NamedTuple):
    child: subprocess.Popen
    pid: int
    editor: Path
    digest: str
    identity: tuple


class Session:
    synthetic = False

    def __init__(self, root, env, engine, runtime, receiver, deadline):
        self.root, self.env, self.deadline = root, env, deadline
        self.engine, self.runtime, self.receiver = engine, runtime, receiver
        self.window = sender.Window(root, deadline - 60_000_000_000)
        self.relay = None
        self.cursor = None
        self.identity = self.pin = None

    def context(self):
        return dict(machine(), engine=f"{self.engine} {self.runtime['version']}",
                    settings=self.receiver.settings(), executable=os.environ["BLENDITY_MEASURE_EXE"],
                    room_sha256=driver.digest(self.root / "project/room.scene"), workload="wall-1", cache="cold")

    def bind_sender(self, child, editor, digest):
        if self.pin is not None or not self.identity:
            raise RuntimeError("unreserved or duplicate sender")
        self.pin = SenderPin(child, child.pid, editor, digest, self.identity)

    def ready(self, pid):
        if self.pin is None or pid != self.pin.pid:
            raise RuntimeError("unexpected sender PID")
        return self.window.ready(pid)

    def pair(self):
        remaining(self.deadline, 120)
        port, code = self.window.pair()
        self.env["BLENDITY_MEASURE_PAIR"] = code
        self.relay = Relay(port, code, self.deadline)
        if self.engine == "unity":
            self.receiver.pair(self.relay.port, sender_pin=self.pin)
        else:
            self.receiver.pair(self.relay.port)
        self.window.focus()
        self.relay.settled(remaining(self.deadline, 60))

    def settled_assets(self):
        self.relay.settled(remaining(self.deadline, 60))
        assets = self.receiver.settled_assets()
        end = self.relay.settled(remaining(self.deadline, 30))
        if self.cursor is not None and self.cursor != end:
            raise ValueError("unattributed sender activity before final inventory")
        self.cursor = end
        return assets

    def set_vertex(self, token, owner, mesh, vertex, target):
        remaining(self.deadline, 30)
        self.receiver.arm(token, owner, mesh, vertex, target)
        begin = self.relay.settled(remaining(self.deadline, 30))
        if begin != self.cursor:
            raise ValueError("unattributed sender activity between edits")
        first, *rest = driver.move_keys(target)
        start = self.window.key(first)
        for key in rest:
            self.window.key(key)
        event = self.receiver.wait_visible(token, remaining(self.deadline, 30))
        if event["token"] != token or event["verified"] is not True:
            raise ValueError("missing verified presentation")
        self.cursor = self.relay.settled(remaining(self.deadline, 30))
        with self.relay.lock:
            return self.relay.traffic.edit(*begin, dict(event, input_ns=start))

    def recovery_observation(self):
        return self.receiver.recovery_observation()

    def bridge_sha256(self):
        return self.receiver.bridge_sha256()

    def close_editor(self, pid):
        self.window.close(pid)


# The Hub pins a one-window reservation in the disposable verification copy only
# after independently checking the host, account, clipboard isolation and workload.
# Neither a caller flag nor a second desktop on the development PC grants a slot.
RESERVATIONS = ()  # (host, account SID, profile path, console session, logon SID, expiry UTC epoch)


def windows_state():
    # Use Windows identities and known folders, independent of subprocess environment overrides.
    command = r"""
$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [Text.Encoding]::UTF8
$id = [Security.Principal.WindowsIdentity]::GetCurrent()
$profile = [Environment]::GetFolderPath('UserProfile')
$session = [Diagnostics.Process]::GetCurrentProcess().SessionId
$whoami = Join-Path ([Environment]::SystemDirectory) 'whoami.exe'
$logon = (& $whoami /logonid | Out-String).Trim()
if ($LASTEXITCODE -ne 0 -or $logon -notmatch '^S-1-5-5-[0-9]+-[0-9]+$') { throw 'No unique logon SID' }
$policy = Get-ItemProperty 'HKLM:\SOFTWARE\Policies\Microsoft\Windows NT\Terminal Services'
$system = Get-ItemProperty 'HKLM:\SOFTWARE\Policies\Microsoft\Windows\System'
$keys = 'HKCU:\Software\Unity Technologies\Unity Editor 5.x'
$journal = (Test-Path -LiteralPath $keys) -and
    (@((Get-Item -LiteralPath $keys).Property | Where-Object { $_ -like 'Blendity.Pair.*' }).Count -gt 0)
$local = @(Get-Process | Where-Object { $_.SessionId -eq $session })
$senders = @($local | Where-Object { $_.ProcessName -match '^Blendity(-full)?$' } |
    ForEach-Object { @{pid=$_.Id; session=$_.SessionId; path=$_.Path} })
$busy = @($local | Where-Object {
    $_.ProcessName -match '^(rdpclip|parsecd?|TeamViewer|AnyDesk|Unity|UnrealEditor(-Cmd)?|blender|Godot.*)$' })
@{hostName=[Environment]::MachineName; sid=$id.User.Value; profile=$profile; session=$session
  logon=$logon; interactive=[Environment]::UserInteractive
  noClipboard=($policy.fDisableClip -eq 1 -and $system.AllowCrossDeviceClipboard -eq 0 -and
               $system.AllowClipboardHistory -eq 0)
  senders=$senders
  clean=(!$journal -and !(Test-Path -LiteralPath "$profile\.blendity") -and $busy.Count -eq 0)
} | ConvertTo-Json -Depth 4 -Compress
"""
    import ctypes
    system = ctypes.create_unicode_buffer(32768)
    if not 0 < ctypes.windll.kernel32.GetSystemDirectoryW(system, len(system)) < len(system):
        raise RuntimeError("unknown Windows system directory")
    shell = Path(system.value) / "WindowsPowerShell/v1.0/powershell.exe"
    data = json.loads(subprocess.check_output([str(shell), "-NoProfile", "-NonInteractive",
                                              "-Command", command], timeout=15).decode("utf-8-sig"))
    data["console"] = ctypes.windll.kernel32.WTSGetActiveConsoleSessionId()
    data["remote"] = ctypes.windll.user32.GetSystemMetrics(0x1000) != 0
    return data


def handle_pid(child):
    # Use the retained Windows Popen process handle, never a fresh lookup by PID.
    import ctypes
    get_pid = ctypes.windll.kernel32.GetProcessId
    get_pid.restype = ctypes.c_ulong
    return get_pid(ctypes.c_void_p(int(child._handle)))


def verify_sender(state, identity, pin):
    rows = state["senders"]
    if not isinstance(rows, list):
        raise RuntimeError("invalid sender inventory")
    if pin is None:
        if rows:
            raise RuntimeError("sender already running before launch")
        return
    if not isinstance(pin, SenderPin) or pin.identity != identity or len(rows) != 1:
        raise RuntimeError("expected exactly one sender in the reserved session")
    row = rows[0]
    if (not pin.pid or pin.pid != pin.child.pid or pin.pid != row["pid"]
            or row["session"] != state["session"] or not row["path"]
            or not pin.editor.is_absolute() or pin.editor.name not in driver.budgets.BASELINE
            or Path(row["path"]) != pin.editor or Path(pin.child.args[0]) != pin.editor
            or handle_pid(pin.child) != pin.pid or driver.digest(pin.editor) != pin.digest
            or pin.child.poll() is not None):
        raise RuntimeError("sender exited or differs from the pinned Q1 child")


def preflight(sender_pin=None):
    if os.name != "nt" or not RESERVATIONS:
        raise RuntimeError("no independently verified disposable Windows reservation")
    state = windows_state()
    identity = tuple(state[key] for key in ("hostName", "sid", "profile", "session", "logon"))
    if (not all(identity)
            or state["profile"] != os.environ.get("BLENDITY_MEASURE_WINDOWS_PROFILE")
            or state["session"] != state["console"] or state["remote"] or not state["interactive"]
            or not state["noClipboard"] or not state["clean"]):
        raise RuntimeError("unsafe measurement account, session, profile or clipboard")
    deadline = int(os.environ["BLENDITY_MEASURE_DEADLINE_NS"])
    seconds = (deadline - time.monotonic_ns()) / 1e9
    if seconds <= 60 or not any(row[:-1] == identity and row[-1] >= time.time() + seconds
                                for row in RESERVATIONS):
        raise RuntimeError("unreserved measurement identity or deadline")
    verify_sender(state, identity, sender_pin)
    return identity


def check_profile(root, env):
    profile = root / "profile"
    for key, suffix in (("USERPROFILE", "."), ("HOME", "."), ("APPDATA", "AppData/Roaming"),
                        ("LOCALAPPDATA", "AppData/Local")):
        expected = profile / suffix
        if (not expected.is_absolute() or Path(env[key]) != expected or not expected.is_dir()
                or expected.resolve(strict=True) != expected):
            raise ValueError(f"unsafe trial path for {key}")
        if key.endswith("APPDATA") and any(expected.iterdir()):
            raise ValueError(f"warm trial path for {key}")


@contextmanager
def managed_receiver(manager, root, env, engine, runtime, deadline):
    receiver = manager.__enter__()
    active = None
    try:
        active = Session(root, env, engine, runtime, receiver, deadline)
        yield active
    finally:
        info = sys.exc_info()
        errors = []
        if active and active.relay:
            try:
                active.relay.close()
            except BaseException as error:
                errors.append(error)
            try:
                driver.save(root / "sender-traffic.json", active.relay.traffic.rows)
            except BaseException as error:
                errors.append(error)
        try:
            manager.__exit__(*info)
        except BaseException as error:
            errors.append(error)
        for name in ("proc", "process", "child"):
            child = getattr(receiver, name, None)
            if child is None:
                continue
            try:
                if child.poll() is None:
                    errors.append(RuntimeError(f"scratch receiver PID {child.pid} still running"))
            except BaseException as error:
                errors.append(error)
        primary = info[1]
        if primary is None and errors:
            primary = errors.pop(0)
        for error in errors:
            if hasattr(primary, "add_note"):
                primary.add_note(f"Q4 cleanup: {error!r}")
            else:
                print(f"Q4 cleanup: {error!r}", file=sys.stderr)
        if info[1] is None and primary is not None:
            raise primary


@contextmanager
def session(root, side, runtime, run_id, env):
    identity = preflight()
    check_profile(root, env)
    engine = os.environ["BLENDITY_MEASURE_ENGINE"]
    if engine not in driver.native127.ROOMS:
        raise ValueError("unknown receiver")
    env["BLENDITY_MEASURE_WINDOWS_PROFILE"] = os.environ["BLENDITY_MEASURE_WINDOWS_PROFILE"]
    deadline = int(os.environ["BLENDITY_MEASURE_DEADLINE_NS"])
    remaining(deadline, 120)
    for suffix in ("BASELINE", "CANDIDATE"):
        key = f"BLENDITY_MEASURE_{engine.upper()}_{suffix}"
        env[key] = os.environ[key]
    env["BLENDITY_MEASURE_DEADLINE_NS"] = str(deadline)
    module = load_receiver(engine)
    sender.preferences(root, driver.ACTIONS)
    manager = module.receiver(root, side, runtime, run_id, env)
    with managed_receiver(manager, root, env, engine, runtime, deadline) as active:
        active.identity = identity
        yield active


def load_receiver(engine):
    if engine not in driver.native127.ROOMS:
        raise ValueError("unknown receiver")
    sys.path.insert(0, str(HERE / "perf127" / engine))
    try:
        return importlib.import_module("native127_" + engine)
    finally:
        sys.path.pop(0)


def plan(args):
    engine = os.environ["BLENDITY_MEASURE_ENGINE"]
    module = load_receiver(engine)
    runtime = driver.native127.select(driver.native127.discover(), engine, args.version)
    name = os.environ["BLENDITY_MEASURE_EXE"]
    builds = {}
    for side in ("baseline", "candidate"):
        path = Path(os.environ[f"BLENDITY_MEASURE_{engine.upper()}_{side.upper()}"])
        editor = getattr(args, side).resolve(strict=True)
        if editor.name != name or not path.is_absolute():
            raise ValueError("wrong executable flavor or relative bridge path")
        digest = driver.digest(path / module.DLL) if engine == "unreal" else module.bridge_digest(path)
        builds[side] = dict(editor_sha256=driver.digest(editor), bridge_sha256=digest)
    # Receiver constructors retain configuration. Only __enter__ stages the project.
    env = dict(os.environ, BLENDITY_MEASURE_DEADLINE_NS="0")
    settings = module.receiver(HERE, "candidate", runtime, "preflight", env).settings()
    context = dict(machine(), settings=settings, engine=f"{engine} {args.version}", executable=name,
                   room_sha256=driver.budgets.ROOM, workload="wall-1", cache="cold")
    data = dict(context=context, agreement=args.agreement, limits=driver.PROPOSED, builds=builds)
    driver.budgets.check_plan(data, driver.budgets.SIDES)
    return data


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description="Inventory the host or prepare a pinned Q1 plan without launching.")
    sub = parser.add_subparsers(dest="action")
    prepare = sub.add_parser("plan")
    prepare.add_argument("version")
    prepare.add_argument("agreement")
    for field in ("baseline", "candidate", "output"):
        prepare.add_argument(field, type=Path)
    options = parser.parse_args()
    if options.action:
        preflight()
        driver.save(options.output, plan(options))
    else:
        print(json.dumps(machine(), indent=2))
