# SPDX-License-Identifier: GPL-2.0-or-later
"""Stock C5 sender on an isolated Windows desktop. No system-wide keys or clipboard reads."""
import ctypes
from ctypes import wintypes as win
import json
from pathlib import Path
import re
import time


def preferences(root, actions):
    # Avoid Alt+F4 and global modifier injection. Only change the fresh Q1 scratch preferences.
    path = root / "prefs_dir/prefs.txt"
    original = path.read_text(encoding="utf8")
    if not all(f"useraction=user.{i}|Room {i}|{cmd}\n" in original
               for i, cmd in enumerate(actions, 1)) or path.is_symlink():
        raise ValueError("unexpected Q1 sender preferences")
    extra = ("window Live Link", "window Scene", "save", "livelink stop")
    verbs = tuple(actions) + extra
    clear = ("window.learn", "edit.rename", "edit.palette", "ui.focus_window", "edit.adjust_last")
    bindings = [f"{name}=" for name in clear]
    lines = ["keymap_preset=Blender", "update_check=0"]
    for i, cmd in enumerate(verbs, 1):
        lines.append(f"useraction=user.{i}|Room {i}|{cmd}")
        bindings.append(f"user.{i}=F{i}")
    lines.append("keymap=" + ";".join(bindings))
    path.write_text("\n".join(lines) + "\n", encoding="utf8")


def pairing(root, pid):
    # Compare the fresh standalone ledger and scene marker as pairbase._scope does.
    prefs = root / "prefs_dir"
    files = list((prefs / "ll126-revisions").glob("*/Blendity.local.settings"))
    if not files:
        return None
    ledger, = files
    rows = ledger.read_text(encoding="utf8").splitlines()
    project = root / "project"
    scene = (project / "room.scene.ll125/identity").read_text(encoding="ascii")
    if (len(rows) != 6 or rows[0] != "revision126" or Path(rows[1]) != project
            or not re.fullmatch("[1-9][0-9]*", rows[3]) or not rows[4].startswith("standalone ")
            or not re.fullmatch("end [0-9]+", rows[5])):
        raise ValueError("unexpected scratch revision store")
    code = "/".join((rows[2], rows[4].split(" ")[1], scene))
    info = json.loads((prefs / "livelink.json").read_bytes())
    if (not re.fullmatch("[a-f0-9]{32}(/[a-f0-9]{32}){2}", code)
            or info["app"] != "Blendity" or info["protocol"] != "blendity-livelink/1"
            or info["scene"] != "room" or info["pid"] != pid or type(info["port"]) is not int
            or not 0 < info["port"] <= 65535):
        raise ValueError("wrong sender, scene or pairing")
    return info["port"], code


class Window:
    def __init__(self, root, deadline):
        self.root, self.deadline = root, deadline
        self.api = ctypes.windll.user32
        self.api.GetForegroundWindow.restype = win.HWND
        self.pid = self.handle = None

    def validate(self, candidate, foreground):
        if not candidate or not self.pid:
            raise RuntimeError("unknown scratch window")
        pid = win.DWORD()
        handle = win.HWND(candidate)
        self.api.GetWindowThreadProcessId(handle, ctypes.byref(pid))
        if pid.value != self.pid or (foreground and self.api.GetForegroundWindow() != candidate):
            raise RuntimeError("scratch sender lost focus or exited")
        name = ctypes.create_unicode_buffer(64)
        self.api.GetClassNameW(handle, name, len(name))
        if name.value != "BlendityWindow":
            raise RuntimeError("not the scratch editor window")
        title = ctypes.create_unicode_buffer(256)
        self.api.GetWindowTextW(handle, title, len(title))
        if not re.fullmatch(r"(room|Shared Room 1\.2\.7)\*? - Blendity", title.value):
            raise RuntimeError("C5 room not active")
        return title.value

    def check(self, candidate=None):
        if time.monotonic_ns() >= self.deadline:
            raise TimeoutError("Hub input window expired")
        return self.validate(self.handle if candidate is None else candidate, True)

    def ready(self, pid):
        self.pid, self.handle = pid, None
        until = time.monotonic() + 60
        while time.monotonic() < until:
            candidate = self.api.GetForegroundWindow()
            try:
                self.check(candidate)
            except RuntimeError:
                time.sleep(.01)
                continue
            self.handle = candidate
            handle = win.HWND(candidate)
            if self.api.IsIconic(handle) or not self.api.IsWindowVisible(handle):
                raise RuntimeError("hidden room")
            # Title is assigned just before present_changed. Require a responsive message
            # loop after that frame and a completed desktop compositor interval.
            result = ctypes.c_size_t()
            if not self.api.SendMessageTimeoutW(handle, 0, 0, 0, 2, 1000, ctypes.byref(result)):
                raise RuntimeError("unresponsive room")
            if ctypes.windll.dwmapi.DwmFlush() != 0:
                raise RuntimeError("no desktop presentation")
            self.check()
            return time.monotonic_ns()
        raise TimeoutError("no interactive scratch room")

    def key(self, key):
        self.check()
        if any(self.api.GetAsyncKeyState(code) & 0x8000 for code in (16, 17, 18, 91, 92)):
            raise RuntimeError("unexpected keyboard modifiers")
        if key.startswith("F"):
            code = 111 + int(key[1:])
        elif key in ("G", "X", "Enter"):
            code = 13 if key == "Enter" else ord(key)
        else:
            code = None
        # Numeric text goes directly to transform_update, without keyboard layout conversion.
        messages = [(256, code), (257, code)] if code else [(258, ord(key))]
        start = time.monotonic_ns()
        for message, value in messages:
            if not self.api.PostMessageW(win.HWND(self.handle), message, value, 0):
                raise RuntimeError("scratch key refused")
        if key != "Enter":
            time.sleep(.05)
        return start

    def pair(self):
        for key in ("F1", "F2", "F6"):
            self.key(key)
        print("On the isolated desktop choose Enable Pairing and Copy Code in the scratch Live Link window.",
              flush=True)
        until = time.monotonic() + 120
        while time.monotonic() < until:
            self.check()
            info = pairing(self.root, self.pid)
            if info:
                return info
            time.sleep(.05)
        raise TimeoutError("stock pairing was not enabled")

    def focus(self):
        print("Focus the scratch Blendity window and leave the pointer over Scene.", flush=True)
        until = time.monotonic() + 60
        while self.api.GetForegroundWindow() != self.handle:
            if time.monotonic() >= until or time.monotonic_ns() >= self.deadline:
                raise TimeoutError("scratch sender not foreground")
            time.sleep(.05)
        for key in ("F7", "F3", "F4", "F5"):
            self.key(key)

    def close(self, pid):
        if not self.handle or self.pid != pid:
            raise RuntimeError(f"no validated C5 window for PID {pid}, supervised recovery required")
        # Closing a validated scratch window is independent of the measurement deadline.
        # A dirty window can prompt. Never send save keys after expiry or a focus change.
        title = self.validate(self.handle, False)
        problem = None
        if "*" in title:
            try:
                self.key("F9")
                self.key("F8")
                until = time.monotonic() + 10
                while "*" in self.check():
                    if time.monotonic() >= until:
                        raise TimeoutError("scratch save did not finish")
                    time.sleep(.05)
            except Exception as error:
                problem = error
        self.validate(self.handle, False)
        if not self.api.PostMessageW(win.HWND(self.handle), 16, 0, 0):
            raise RuntimeError(f"scratch close refused for PID {pid}") from problem
        if problem:
            raise RuntimeError(f"check scratch save prompt for PID {pid}: {problem}") from problem
