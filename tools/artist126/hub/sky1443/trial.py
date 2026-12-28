# SPDX-License-Identifier: GPL-2.0-or-later
"""Diagnostic inputs and evidence checks only. No native launch authority."""
import hashlib
import json
import random
import shutil
from pathlib import Path

HERE = Path(__file__).resolve().parent
SAVED = "70d8fa45db837fd58c28bf51f30746de2063be47d9379d17618cffe6e294e727"
PROJECT = """config_version=5
[application]
config/name="Sky1443"
[editor_plugins]
enabled=PackedStringArray("res://addons/observer/plugin.cfg")
[rendering]
renderer/rendering_method="gl_compatibility"
"""
PLUGIN = """[plugin]
name="Sky1443"
description="Disposable shutdown observer"
author="Blendity"
version="1"
script="observer.gd"
"""


def plan():
    arms = []
    for kind, levels in (("blank", [[0]]), ("native", [[0], [128], [256]]),
                         ("saved", [[256]]), ("linked", [[0], [128], [256], [256, 256], [256, 128]])):
        for sizes in levels:
            for detach in ([False, True] if sizes == [256] and kind in ("native", "linked") else [False]):
                arms.append(dict(kind=kind, sizes=sizes, detach=detach, save=len(sizes) > 1))
    rng = random.Random(1443)
    return [dict(arm, block=block, index=i) for block in range(3)
            for i, arm in enumerate(rng.sample(arms, len(arms)))]


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def stage(root, arm, bridge, saved):
    require(arm in plan() and root.is_absolute() and root.resolve() == root, "invalid stage")
    root.mkdir()
    project = root / "project"
    plugin = project / "addons/observer"
    plugin.mkdir(parents=True)
    (project / "project.godot").write_text(PROJECT, encoding="utf8")
    (plugin / "plugin.cfg").write_text(PLUGIN, encoding="utf8")
    shutil.copyfile(HERE / "observer.gd", plugin / "observer.gd")
    scene = project / "trial.tscn"
    if arm["kind"] == "saved":
        require(digest(saved) == SAVED, "wrong retained fixture")
        shutil.copyfile(saved, scene)
    else:
        scene.write_text('[gd_scene format=3]\n[node name="Trial" type="Node3D"]\n', encoding="utf8")
    if arm["kind"] == "linked":
        shutil.copytree(bridge, project / "addons/blendity_livelink")
    return project


def snapshot(size):
    messages = [dict(t="sync", scene="Sky1443", objects=0),
                dict(t="world", mode="gradient" if size else "color"), dict(t="sync_end")]
    return b"".join(json.dumps(m).encode() + b"\n" for m in messages)


def valid_hello(h):
    return (h["t"] == "client" and h["app"] == "Godot 4.7.2-stable (official)"
            and h["bridge"] == "1.2.6")


def lifetime(values, count):
    return len(values) == count and all(type(value) is bool for value in values)


def validate(report, arm, pid, before, after, hellos):
    require(report["pid"] == pid and report["editor"] is True and report["scene"] not in ("", "0") and
            report["version"] == "4.7.2-stable (official)" and report["plan"] == arm, "wrong process or plan")
    linked = arm["kind"] == "linked"
    require(len(hellos) == (len(arm["sizes"]) if linked else 0) and
            all(valid_hello(h) for h in hellos), "wrong connections")
    require(report["hash"] == after and (before != after) == arm["save"], "unexpected save")
    skies = set()
    resources = set()
    last = 0
    for row, size in zip(report["samples"], arm["sizes"], strict=True):
        require(row["start"] >= last and row["end"] >= row["start"] + 8, "missing frames")
        last = row["end"]
        require(row["size"] == size and bool(row["world"]) == (arm["kind"] != "blank")
                and bool(row["sky"]) == bool(size) and bool(row["rid"]) == bool(size), "wrong sky")
        if size:
            require(row["sky"] not in skies and row["rid"] != "0" and row["rid"] not in resources, "stale sky")
            skies.add(row["sky"])
            resources.add(row["rid"])
        require(lifetime(row["alive"], len(skies)) and (not size or row["alive"][-1] is True), "lost sky")
        if linked:
            require(row["counts"] == {"sync": 1, "world": 1, "sync_end": 1}, "wrong sync")
    require(report["detached"] is arm["detach"] and report["frame"] >= last + 8 * arm["detach"]
            and (not arm["detach"] or report["children"] == 0), "incomplete teardown")
    require(lifetime(report["alive"], len(skies)) and lifetime(report["samples"][-1]["held"], len(skies)), "missing lifetime")


def pairs(allocations):
    """Count disjoint adjacent equal-size IDs. Preserve every unmatched allocation in the raw log."""
    result = {349524: 0, 87380: 0}
    previous = None
    for key in sorted(allocations):
        size = allocations[key]
        if previous == key - 1 and size in result and allocations[previous] == size:
            result[size] += 1
            previous = None
        else:
            previous = key
    return result
