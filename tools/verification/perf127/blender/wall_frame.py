# SPDX-License-Identifier: GPL-2.0-or-later
"""External observer for a new factory-startup Blender process only."""
import hashlib
import json
import math
import os
from pathlib import Path
import sys
import time
import traceback

import bpy
from bpy_extras.view3d_utils import location_3d_to_region_2d

sys.path.insert(0, str(Path(__file__).resolve().parent))
from native127_blender import OWNERS, SETTINGS, bridge_digest, require, write


def identity(data):
    return f"{data.bl_rna.identifier}:{data.session_uid}"


def inventory(link):
    assets = dict(meshes=[], materials=[], textures=[])
    for oid in OWNERS:
        record, obj = link.mirror126.check(link.applier, oid)
        if not obj or record["state"] != "live" or obj.type != "MESH" or not obj.visible_get():
            return None
        if not obj.data.vertices or not obj.material_slots:
            return None
        assets["meshes"].append(identity(obj.data))
        for slot in obj.material_slots:
            mat = slot.material
            if not mat:
                return None
            assets["materials"].append(identity(mat))
            if mat.node_tree:
                for node in mat.node_tree.nodes:
                    if node.type == "TEX_IMAGE" and node.image and node.image.has_data:
                        assets["textures"].append(identity(node.image))
    return assets if len(assets["textures"]) >= 2 else None


def embedded_recovery(link, catalog):
    """Logical index bytes and verified retained geometry counts, never a disk size."""
    mirror, target = link.mirror126, link.applier
    state = mirror.catalog
    state.current(mirror, target, link.session)
    raw = target.collection[catalog.INDEX]
    index = json.loads(raw)
    recovery = index["folders"]["Recovery"]
    require(index["v"] == 1 and set(recovery) == set(state.recovery), "catalog recovery drift")
    _, meshes = catalog.scan(target)
    counts = dict(vertices=0, edges=0, polygons=0, loops=0)
    for key in recovery:
        mesh, item = meshes[key]
        require(item["state"] == "recovery" and mesh.use_fake_user and mesh.users == 1
                and index["pins"][key] == mesh[catalog.TAG] and catalog.eligible(mesh, item)
                and state.recovery[key] == (mesh.name_full, item["at"]), "unverified recovery pin")
        for field in counts:
            counts[field] += len(getattr(mesh, field))
    encoded = raw.encode("utf8")
    return dict(index_utf8_bytes=len(encoded), index_sha256=hashlib.sha256(encoded).hexdigest(),
                recovery_meshes=len(recovery), catalog_pins=len(index["pins"]), **counts)


def check_paths(root):
    paths = {}
    for key in ("CONFIG", "DATAFILES", "SCRIPTS", "EXTENSIONS"):
        path = Path(bpy.utils.user_resource(key)).resolve(strict=True)
        require(path == root / key.lower(), "unexpected Blender resource " + key)
        paths[key] = str(path)
    for key, subdir in (("APPDATA", "profile/AppData/Roaming"), ("LOCALAPPDATA", "profile/AppData/Local"),
                        ("BLENDER_USER_CACHE", "cache")):
        path = Path(os.environ[key]).resolve(strict=True)
        require(path == root / subdir, "unexpected receiver path " + key)
        paths[key] = str(path)
    return paths


class Observer:
    def __init__(self, root, config, bridge):
        self.root, self.config, self.bridge = root, config, bridge
        self.link = bridge.LINK
        self.binding = self.sock = self.last = None
        self.stage = self.frame = 0
        self.area = next(a for a in bpy.context.screen.areas if a.type == "VIEW_3D")
        space = self.area.spaces.active
        space.shading.type = "WIREFRAME"
        space.shading.show_xray_wireframe = True
        space.overlay.show_overlays = False
        view = space.region_3d
        view.view_perspective = "ORTHO"
        view.view_location = (0, 0, 1.5)
        view.view_distance = 14
        view.view_rotation = (math.sqrt(.5), math.sqrt(.5), 0, 0)
        for obj in bpy.context.scene.objects:
            obj.hide_set(True)

    def connected(self):
        link = self.link
        if self.sock is None:
            if link.pending or (link.sock and not link.mirror126.binding):
                return False
            require(link.sock and link.mirror126.binding, link.status)
            self.sock, self.binding = link.sock, link.mirror126.binding.copy()
            require(self.sock.getpeername() == ("127.0.0.1", self.config["port"]), "wrong relay")
            require("/".join(link.mirror126.scope) == self.config["pair"], "wrong scope")
            write(self.root / "connected.json", dict(
                run=self.config["run"], pid=os.getpid(), version=".".join(map(str, bpy.app.version)),
                settings=SETTINGS,
                digest=bridge_digest(Path(self.bridge.__file__).parent)))
        require(link.sock is self.sock and link.mirror126.binding == self.binding, "connection changed")
        return True

    def poll(self):
        try:
            if (self.root / "close").exists() or time.monotonic_ns() >= self.config["deadline"]:
                return self.quit()
            if (self.root / "error.json").exists():
                return self.quit()
            if self.connected() and (self.root / f"arm-{self.stage}.json").is_file():
                self.area.tag_redraw()
            return .01
        except Exception:
            write(self.root / "error.json", traceback.format_exc())
            return self.quit()

    def quit(self):
        bpy.types.SpaceView3D.draw_handler_remove(self.handler, "WINDOW")
        self.bridge.unregister()
        bpy.ops.wm.quit_blender()

    def draw(self):
        if bpy.context.area != self.area or not self.sock or (self.root / "error.json").exists():
            return
        self.frame += 1
        path = self.root / f"arm-{self.stage}.json"
        if not path.is_file():
            return
        try:
            self.observe(json.loads(path.read_text(encoding="utf8")))
        except Exception:
            write(self.root / "error.json", traceback.format_exc())

    def observe(self, request):
        link = self.link
        require(link.sock is self.sock and link.mirror126.binding == self.binding, "lost pairing")
        record, wall = link.mirror126.check(link.applier, 10)
        stamp = record.get("stamps", {}).get("mesh")
        if not wall or not stamp or stamp[1] != "final" or wall.name != "Wall 1":
            return
        if 1 <= self.stage <= 10 and stamp[0] <= request["previous"]:
            return
        ctx = bpy.context
        space = ctx.space_data
        require(space.shading.type == "WIREFRAME" and space.shading.show_xray_wireframe
                and ctx.region_data.view_perspective == "ORTHO", "viewport changed")
        view = ctx.region_data
        require(math.isclose(view.view_distance, 14, abs_tol=1e-4)
                and all(abs(a - b) < 1e-4 for a, b in zip(view.view_location, (0, 0, 1.5)))
                and all(abs(a - b) < 1e-4 for a, b in zip(view.view_rotation,
                    (math.sqrt(.5), math.sqrt(.5), 0, 0))), "camera changed")
        evaluated = wall.evaluated_get(ctx.evaluated_depsgraph_get())
        if not evaluated.data.vertices:
            return
        vertex = evaluated.data.vertices[0].co
        pixel = location_3d_to_region_2d(ctx.region, ctx.region_data, evaluated.matrix_world @ vertex)
        if pixel is None or not (0 <= pixel.x < ctx.region.width and 0 <= pixel.y < ctx.region.height):
            return
        if not math.isclose(vertex.x, request["target"], abs_tol=1e-5):
            return
        assets = inventory(link)
        if not assets:
            return
        if self.stage in (0, 11) and not self.quiet(assets):
            return
        row = dict(request, frame=self.frame, visible_x=vertex.x, revision=stamp[0], owners=OWNERS,
                   pixel=list(pixel), **assets)
        if self.stage in (0, 11):
            row["embedded"] = embedded_recovery(link, self.bridge.sync126.catalog126)
        write(self.root / f"frame-{self.stage}.json", row)
        self.stage += 1
        self.last = None

    def quiet(self, assets):
        link = self.link
        if (not link.mirror126.catalog.receipt or getattr(link.applier, "catalog_due126", None)
                or link.session.outgoing or link.session.jobs or link.applier.pending_skins
                or link.stream._pos != len(link.stream._buf) or link.applier.seen is not None):
            self.last = None
            return False
        state = (link.messages, assets)
        if not self.last or self.last[0] != state:
            self.last = (state, time.monotonic())
        return time.monotonic() - self.last[1] >= .5


def main():
    root = Path(sys.argv[-1]).resolve(strict=True)
    require(root == Path.cwd() and not bpy.app.background and not bpy.data.filepath
            and "--factory-startup" in sys.argv, "requires isolated foreground Blender")
    config = json.loads((root / "config.json").read_text(encoding="utf8"))
    config["pair"] = os.environ.pop("BLENDITY_MEASURE_PAIR")
    require(time.monotonic_ns() < config["deadline"], "expired receiver slot")
    write(root / "paths.json", check_paths(root))
    package = root / "blendity_livelink"
    require(bridge_digest(package) == config["digest"], "wrong package")
    sys.dont_write_bytecode = True
    sys.path.insert(0, str(root))
    import blendity_livelink as bridge
    require(Path(bridge.__file__).resolve() == package / "__init__.py", "wrong import")
    bridge._pair = lambda: config["pair"]
    if hasattr(bpy.context.preferences.view, "use_save_prompt"):
        bpy.context.preferences.view.use_save_prompt = False
    bridge.register()
    observer = Observer(root, config, bridge)
    require(bridge.LINK.connect(config["port"]), bridge.LINK.status)
    observer.handler = bpy.types.SpaceView3D.draw_handler_add(observer.draw, (), "WINDOW", "POST_PIXEL")
    bpy.app.timers.register(observer.poll)


if __name__ == "__main__":
    main()
