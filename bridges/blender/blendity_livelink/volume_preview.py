# SPDX-License-Identifier: GPL-2.0-or-later
"""Explicit, single-group Blender inspection. Never invoked by a network message.

Use with preview(scene, "12", trusted_bindings) as report around a synchronous
camera capture. report.boundaries holds world-space box corners per member/part.
Call report.draw() from a POST_VIEW callback for a viewport wire overlay.
"""
from contextlib import contextmanager
from dataclasses import dataclass, field
from itertools import product
import json
import math

from . import ac123, vg124


@dataclass
class Report:
    boundaries: dict = field(default_factory=dict)
    warnings: list = field(default_factory=list)
    color: tuple = (1, 1, 1, 1)
    exposure_ev: float = 0.0

    def draw(self):
        if not self.boundaries:
            return
        import gpu
        from gpu_extras.batch import batch_for_shader
        lines = [box[j] for box in self.boundaries.values() for i in range(8)
                 for bit in (1, 2, 4) if not i & bit for j in (i, i | bit)]
        shader = gpu.shader.from_builtin("UNIFORM_COLOR")
        batch = batch_for_shader(shader, "LINES", {"pos": lines})
        shader.bind()
        shader.uniform_float("color", self.color)
        batch.draw(shader)


def _snapshot(scene, gid):
    vg124.identity(gid)
    owners, members = {}, []
    header = digest = None
    for obj in scene.objects:
        if vg124.KEY not in obj:
            continue
        data = json.loads(obj[vg124.KEY])
        vg124.integer(data["version"], 1, 1)
        for group in data["groups"]:
            if group["group"] != gid:
                continue
            raw = obj["blendity_id"]
            oid = int(vg124.identity(str(raw) if type(raw) is int else raw))
            subset = group.pop("members")
            vg124.require(oid not in owners and subset and all(m["owner"] == str(oid) for m in subset))
            if header is None:
                header = group
                digest = data.get("complete", {}).get(gid)
                encoded = vg124.encode(header)
                vg124.settings(dict(header, count=1))
                vg124.identity(header["seq"])
            vg124.require(encoded == vg124.encode(group) and digest == data.get("complete", {}).get(gid))
            owners[oid] = obj
            members.extend(subset)
            vg124.require(len(members) <= 65535)
    if not header or digest != vg124.fingerprint(header, members):
        raise ValueError("Group missing, incomplete or changed. Resync all owners.")
    return header, members, owners


def _cross(a, b):
    x, y, z = a
    i, j, k = b
    return y*k-z*j, z*i-x*k, x*j-y*i


def _dot(a, b):
    return sum(x*y for x, y in zip(a, b))


def _transform(rows, point):
    return tuple(_dot(row, (*point, 1)) for row in rows[:3])


def _bounds(points):
    # A flat hull cannot define a volume.
    offsets = [tuple(x-y for x, y in zip(p, points[0])) for p in points]
    axis = max(offsets, key=lambda p: _dot(p, p))
    normal = max((_cross(axis, p) for p in offsets), key=lambda p: _dot(p, p))
    vg124.require(any(abs(_dot(normal, p)) > 1e-12 for p in offsets))
    return product(*[(min(values), max(values)) for values in zip(*points)])


def _corners(half):
    return product(*[(-h, h) for h in half])


def _analytic(item):
    local = item["local"]
    rows = [local[i::4] for i in range(3)]
    points = _corners(item["half"]) if item["shape"] == "box" else _bounds(item["vertices"])
    for point in points:
        x, y, z = _transform(rows, point)
        yield -x, -z, y  # Native Blendity to glTF reflects X first.


def _trigger(part):
    shape = part["shape"]
    if shape == "hull":
        points = _bounds(part["vertices"])
    elif shape == "box":
        points = _corners([s/2 for s in part["size"]])
    else:
        r = part["radius"]
        points = _corners((r, part.get("height", 2*r)/2, r))
    q = part["rotation"]
    for point in points:
        uv = _cross(q[:3], point)
        uuv = _cross(q[:3], uv)
        x, y, z = (c + p + 2*(q[3]*a+b) for c, p, a, b in zip(part["center"], point, uv, uuv))
        yield x, -z, y  # AC2 already uses glTF axes.


def _world(obj, points):
    rows = [tuple(row) for row in obj.matrix_world]
    if obj.type in ("CAMERA", "LIGHT"):
        # Undo apply.FIX as for parented children.
        points = ((-x, z, y) for x, y, z in points)
    box = tuple(_transform(rows, p) for p in points)
    vg124.require(all(math.isfinite(v) for p in box for v in p))
    edges = [tuple(x-y for x, y in zip(box[i], box[0])) for i in (1, 2, 4)]
    vg124.require(abs(_dot(edges[0], _cross(edges[1], edges[2]))) > 1e-12)
    return box


def _geometry(report, members, owners):
    triggers, parts = {}, {}
    for item in members:
        oid = vg124.member(item, owners.get, triggers)
        obj = owners[oid]
        if not item["enabled"]:
            continue
        mid = item["id"]
        if item["shape"] in ("box", "convex"):
            report.boundaries[mid, "0"] = _world(obj, _analytic(item))
            continue
        if oid not in parts:
            ac = json.loads(obj["blendity_collider"])
            ac123.snapshot(ac, None, b"")
            parts[oid] = {p["part"]: p for p in ac["parts"] if p["trigger"]}
        selected = parts[oid] if item["shape"] == "all" else [item["part"]]
        if len(report.boundaries) + len(selected) > 65535:
            raise ValueError("Too many trigger bounds for preview.")
        for pid in selected:
            report.boundaries[mid, pid] = _world(obj, _trigger(parts[oid][pid]))


def _exposure(effect, bindings, gid):
    matches = [(local, enabled) for group, local, enabled in bindings
               if group == gid and local["id"] == effect["id"]]
    if len(matches) != 1 or matches[0][1] is not True:
        raise ValueError("Missing, disabled or ambiguous local binding.")
    local = matches[0][0]
    vg124.effect(local)
    if any(local[k] != effect[k] for k in ("purpose", "key", "version", "fields")):
        raise ValueError("Source profile changed. Review local binding.")
    fields = effect["fields"]
    if (not effect["key"] or effect["version"] != 1 or effect["purpose"] != "post_processing"
            or "exposure" not in fields or fields["exposure"]["type"] != "number"):
        raise ValueError("Only post_processing v1 exposure is supported.")
    limits = {"exposure": 32, "contrast": 4, "saturation": 4, "tint_r": 1, "tint_g": 1,
              "tint_b": 1, "bloom": 1, "vignette": 1}
    for key, data in fields.items():
        if key == "smooth" and data["type"] == "bool":
            continue
        lo = -32 if key == "exposure" else 0
        vg124.require(key in limits and data["type"] == "number" and lo <= data["value"] <= limits[key])
    return fields["exposure"]["value"]


def inspect_group(scene, gid, bindings=()):
    """Validate saved owner copies before offering a preview. No scene edits."""
    report = Report()
    try:
        group, members, owners = _snapshot(scene, gid)
        if not group["enabled"]:
            raise ValueError("Group disabled.")
        report.color = tuple(group["color"])
        _geometry(report, members, owners)
        if not report.boundaries:
            raise ValueError("No enabled members.")
    except (KeyError, ValueError, TypeError, AttributeError, OverflowError, RecursionError) as exc:
        return Report(warnings=[f"Group {gid} unavailable. Check collider source and resync. {exc}"])

    if not group["cameras"] or not group["mask"] or not group["weight"]:
        report.warnings.append("Camera preview disabled by group settings.")
        return report
    effects = {e["id"]: e for e in group["effects"]}
    bindings = tuple(bindings)
    for pid in group["profiles"]:
        if pid not in effects:
            report.warnings.append(f"Profile {pid} unresolved.")
            continue
        try:
            effect = effects[pid]
            report.exposure_ev += group["weight"] * _exposure(effect, bindings, gid)
            if len(effect["fields"]) > 1:
                report.warnings.append(f"Profile {pid} previews exposure only.")
        except (KeyError, ValueError, TypeError, AttributeError, OverflowError) as exc:
            report.warnings.append(f"Profile {pid} skipped. {exc}")
    return report


@contextmanager
def preview(scene, gid, bindings=()):
    report = inspect_group(scene, gid, bindings)
    view = scene.view_settings
    before = view.exposure
    applied = None
    try:
        if report.exposure_ev:
            target = before + report.exposure_ev
            if -32 <= target <= 32:
                view.exposure = target
                applied = view.exposure
            else:
                report.warnings.append("Combined exposure out of range. Look skipped.")
                report.exposure_ev = 0
        yield report
    finally:
        if applied is not None and view.exposure == applied:
            view.exposure = before
