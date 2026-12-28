# SPDX-License-Identifier: GPL-2.0-or-later
"""Authored Live Link gallery fixtures and staged observations."""


def points(*samples):
    return [dict(tick=tick, xyz=list(xyz)) for tick, *xyz in samples]


def edit(tick, target, field, before, after):
    return dict(tick=tick, target=target, field=field, before=before, after=after)


def probe(tick, xyz, observe):
    return dict(tick=tick, xyz=xyz, observe=observe)


def capture(tick, xyz, target, **settings):
    return dict(tick=tick, xyz=xyz, target=target, **settings)


def outdoor():
    route = points((0, 8, 1, 8), (60, 24, 1, 8), (120, 24, 1, 24),
                   (180, 8, 1, 24), (240, 8, 1, 8), (300, 24, 1, 24),
                   (360, 24, 1, 24), (420, 24, 1, 24))
    route[5]["mode"] = "teleport"
    # Terrain is tiled with an exact common border and matching top elevation.
    tiles = [[0, -1, 0, 16, 0, 16], [16, -1, 0, 32, 0, 16],
             [16, -1, 16, 32, 0, 32], [0, -1, 16, 16, 0, 32]]
    solids = {10 + i: [tile] for i, tile in enumerate(tiles)}
    for i, (x, z) in enumerate(((4, 4), (20, 4), (20, 20), (4, 20))):
        solids[20 + i] = [[x, 0, z, x + 1, 3, z + 1]]
    volumes = [(10+i, [x, 0, z, X, 4, Z]) for i, (x, _, z, X, _, Z) in enumerate(tiles)]
    groups = [(label, [i + 1], "trigger", f"cell.{label.lower()}")
              for i, label in enumerate(("SW", "SE", "NE", "NW"))]
    record = dict(
        route=route,
        edits=[edit(360, 90, "sun_yaw_pitch_deg", [35, 45], [125, 25]),
               edit(420, 12, "terrain_lod", 0, 1)],
        probes=[probe(30, [16, 0, 8], "Terrain height and downward seam coverage"),
                probe(90, [24, 0, 16], "Terrain height and downward seam coverage"),
                probe(150, [16, 0, 24], "Terrain height and downward seam coverage"),
                probe(210, [8, 0, 16], "Terrain height and downward seam coverage"),
                probe(420, [20, 0, 20], "Prop 22 contact shadow and terrain coverage")],
        captures=[capture(tick, [29, 8, 29], [20, 1, 20]) for tick in (300, 360, 420)],
        bindings=[dict(group=100+i, key=f"cell.{label.lower()}", owner=10+i,
                       dependent_prop=20+i) for i, label in enumerate(("SW", "SE", "NE", "NW"))],
        overrides=[dict(target=22, field="receiver_local_marker_visible", value=False)],
        failures=[dict(tick=330, inject="Repeat entry for NE at the same applied revision",
                       expect="One entry and one prop instance in NE")],
        setup=["Create a directional sun named Gallery Sun as logical target 90 at yaw 35 and pitch 45 degrees.",
               "Set the LOD0 surface of tile 12 to a 4 by 4 subdivision at y=0 and LOD1 to one quad at y=0. Keep the same border, prop and material in both.",
               "Configure local cell activation using the listed bindings. Keep the active cell and its shadow dependencies resident. Share one mesh for the four props.",
               "At tick 300 teleport from SW to NE without processing intermediate samples. After completing the route, unload all four cells and sample shared memory before and after unload."],
        expected=dict(vg_edges=[[0, 100, "Enter"], [60, 100, "Exit"], [60, 101, "Enter"],
                                [120, 101, "Exit"], [120, 102, "Enter"], [180, 102, "Exit"],
                                [180, 103, "Enter"], [240, 103, "Exit"], [240, 100, "Enter"],
                                [300, 100, "Exit"], [300, 102, "Enter"]],
                      terrain_seam_heights=[0, 0, 0, 0],
                      active_prop_at_waypoints=[20, 21, 22, 23, 20, 22, 22, 22],
                      teleport_intermediate_entries=0, orphan_props_after_unload=0,
                      lod="Same border and prop shadow dependency after LOD1",
                      memory="Record retained shared mesh bytes before and after unload"),
    )
    return "Outdoor", solids, volumes, groups, record


def night():
    route = points((0, 2, 1.6, 3), (60, 6, 1.6, 3), (120, 10, 1.6, 3),
                   (180, 14, 1.6, 3), (240, 18, 1.6, 3), (300, 18, 1.6, 3))
    solids = {10: [[0, -0.3, 0, 20, 0, 8]], 11: [[0, 0, 7, 20, 5, 8]],
              12: [[8, 2, 6.8, 12, 4, 7]], 13: [[3, 0, 4, 17, 0.02, 7]],
              14: [[1, 0, 0, 3, 5, 1], [17, 0, 0, 19, 5, 1]]}
    volumes = [(10, [4, 0, 2, 16, 4, 6])]
    groups = [("Reflection lane", [1], "trigger", "reflection.lane")]
    record = dict(
        route=route,
        edits=[edit(60, 12, "emissive_strength", 2, 8),
               edit(120, 91, "dynamic_light_intensities", [0, 50, 100], [100, 50, 0]),
               edit(180, 91, "dynamic_light_intensities", [100, 50, 0], [0, 50, 100]),
               edit(300, 12, "emissive_strength", 8, 2)],
        probes=[probe(60, [10, 3, 6.8], "Linear emissive luminance and clipped highlight pixels"),
                probe(120, [8, 0.02, 5], "Reflection orientation and linear luminance"),
                probe(180, [14, 0.02, 5], "Reflected highlight of moving light array"),
                probe(300, [10, 3, 6.8], "Restored sign luminance and texture upload delta")],
        captures=[capture(p["tick"], p["xyz"], [10, 2, 6.8], exposure_ev=0) for p in route],
        bindings=[dict(group=100, key="reflection.lane", action="record_camera_entry_exit")],
        overrides=[dict(target=13, field="receiver_local_roughness", value=0.15)],
        failures=[dict(tick=150, inject="Interrupt after the array update and replay its revision",
                       expect="Keep the last complete state and create no duplicate light")],
        setup=["Make object 12 an emissive sign with a constant amber color and initial strength 2. Keep the same texture throughout and include the sign in baked GI.",
               "Assign a glossy non-emissive material to object 13 and place a reflection probe at [10, 2, 5] with coverage x=3..17, y=0..5, z=3..7.",
               "Set up three dynamic-only lights under logical target 91 at [6, 3, 5], [10, 3, 5] and [14, 3, 5]. Enter intensities in that order using the same receiver unit for all three.",
               "Lock exposure at EV 0. Compare linear HDR and display output separately and log the clipped-pixel count and texture bytes for each edit."],
        expected=dict(vg_edges=[[60, 100, "Enter"], [240, 100, "Exit"]],
                      sign_dirty_gi_ticks=[60, 300], dynamic_only_ticks=[120, 180],
                      texture_uploads_after_baseline=0, sign_strength=[2, 8, 8, 8, 8, 2],
                      reflection="Brightest array lamp moves from east to west and back. Compare its reflection to the moved source at matched exposure."),
    )
    return "Night", solids, volumes, groups, record


def underwater():
    route = points((0, -1, 1.6, 3), (60, 3, 1.6, 3), (120, 6, 1.6, 3),
                   (180, 9, 1.6, 3), (240, 14, 1.6, 3), (300, 9, 1.6, 3),
                   (360, 9, 1.6, 3), (420, 9, 1.6, 3), (480, 14, 1.6, 3))
    solids = {10: [[0, -1, 0, 6, 0, 6], [0, 0, 0, 6, 3, 0.25]],
              11: [[6, -1, 0, 12, 0, 6], [6, 0, 0, 12, 3, 0.25]],
              12: [[12, -1, 0, 18, 0, 6], [12, 0, 0, 18, 3, 0.25], [17, 0, 0, 18, 4, 6]],
              13: [[-3, -1, 0, 0, 0, 6]]}
    volumes = [(10, [0, 0, 0, 6, 3, 6]), (11, [6, 0, 0, 12, 3, 6])]
    groups = [("Adjoining pools", [1, 2], "water", "pool.fx")]
    record = dict(
        route=route,
        edits=[edit(360, 100, "receiver_binding_enabled", True, False),
               edit(420, 100, "receiver_binding_enabled", False, True)],
        probes=[probe(119, [5.95, 1.6, 3], "Left side of seam has active water effects"),
                probe(120, [6, 1.6, 3], "Exact seam has active effects at the same values"),
                probe(121, [6.05, 1.6, 3], "Right side has active effects at the same values"),
                probe(240, [14, 1.6, 3], "Dry room restores fog, tint, sound and underwater overlay"),
                probe(360, [9, 1.6, 3], "Inert last binding restores dry effects while inside")],
        captures=[capture(p["tick"], p["xyz"], [p["xyz"][0] + 1, 1.6, 3]) for p in route],
        bindings=[dict(group=100, key="pool.fx", effects=["fog", "tint", "sound", "water_overlay"],
                       surface_y=3, wet_fog_density=0.12, wet_tint_rgb=[0.55, 0.8, 0.95],
                       wet_sound_cutoff_hz=600, wet_overlay_weight=1)],
        overrides=[dict(target=100, field="receiver_local_dry_fog_density", value=0.02)],
        failures=[dict(tick=360, inject="Disable the only local effect binding while submerged",
                       expect="Effects restore while group occupancy is unchanged and missing binding is inert")],
        setup=["Set up one local water effect binding for the two parts of group 100. The profile surface is y=3. Set local dry fog density 0.02, neutral tint, 22 kHz sound cutoff and zero overlay weight.",
               "Walk camera and body together through both pools into the dry room and back. Sample both sides and the exact shared face at the listed seam poses.",
               "Apply binding changes at the listed ticks before evaluating effects. Capture restored dry values and untouched group occupancy. In Blender inspect metadata and preview."],
        expected=dict(vg_edges=[[60, 100, "Enter"], [240, 100, "Exit"],
                                [300, 100, "Enter"], [480, 100, "Exit"]],
                      wet_effect_ticks=[60, 120, 180, 300, 420],
                      restored_ticks=[240, 360, 480], seam_fades=0,
                      callbacks_without_binding=0),
    )
    return "Underwater", solids, volumes, groups, record


def character():
    route = points((0, 0.5, 1, 3), (60, 3, 1, 3), (120, 5, 1, 3),
                   (180, 7, 1, 3), (240, 9, 1, 3), (300, 11.5, 1, 3))
    solids = {10: [[0, -0.25, 0, 6, 0, 6], [0, 0, 5.8, 6, 4, 6]],
              11: [[6, -0.25, 0, 12, 0, 6], [6, 0, 5.8, 12, 4, 6]],
              20: [[-0.3, 0, -0.15, 0.3, 0.8, 0.15], [-0.2, 0.8, -0.15, 0.2, 1.2, 0.15]],
              21: [[-0.23, 1.1, -0.18, 0.23, 1.25, 0.18]]}
    volumes = [(10, [1, 0, 0, 6, 3, 6]), (11, [6, 0, 0, 11, 3, 6])]
    groups = [("Warm probe cell", [1], "trigger", "probe.warm"),
              ("Cool probe cell", [2], "trigger", "probe.cool")]
    record = dict(
        route=route,
        edits=[edit(60, 20, "head_local_z_angle_deg", 0, 25),
               edit(120, 20, "expression_morph_weight", 0, 0.75),
               edit(180, 20, "skin_roughness", 0.65, 0.35),
               edit(240, 92, "camera_lens_mm", 50, 85),
               edit(300, 20, "head_local_z_angle_deg", 25, 0)],
        probes=[probe(120, [5, 1, 3], "Warm probe and expression shape at weight 0.75"),
                probe(180, [7, 1, 3], "Cool probe, skin roughness and hair alpha edge"),
                probe(240, [9, 1, 3], "Head silhouette and hair alpha in the closer framing")],
        captures=[capture(p["tick"], [p["xyz"][0], 1.5, 0.7], p["xyz"],
                          lens_mm=50 if p["tick"] < 240 else 85) for p in route],
        bindings=[dict(group=100, key="probe.warm", light_rgb=[1, 0.65, 0.4]),
                  dict(group=101, key="probe.cool", light_rgb=[0.4, 0.65, 1])],
        overrides=[dict(target=21, field="receiver_local_alpha_cutoff", value=0.45)],
        failures=[dict(tick=210, inject="Reconnect a receiver using a stale morph update",
                       expect="Keep expression weight 0.75 or report unsupported morph with fallback")],
        setup=["Use object 20 as the actor mesh, parent object 21 as hair and remove both proxy colliders before moving. Place the actor at each route sample with its origin 1 m below the listed point.",
               "Create Root and Head bones locally at [0, 0, 0] and [0, 0.8, 0]. Bind torso vertices to Root and head vertices and hair to Head with full weights. Create an Expression morph that moves head vertices with z < 0 by -0.08 m on Z at weight 1.",
               "Use skin base RGB [0.6, 0.25, 0.15] with initial roughness 0.65. Add an alpha-tested hair card on the front plane of object 21 with a two-column mask of alpha 0.25 and 0.75. Set receiver local cutoff to 0.45.",
               "Calibrate a warm probe at [3, 1, 3] and a cool one at [9, 1, 3] using the listed colors. Use a 36 mm sensor and record camera 92 at the listed capture poses. Report editability of clips, rigs and morphs separately from received vertex positions."],
        expected=dict(vg_edges=[[60, 100, "Enter"], [180, 100, "Exit"],
                                [180, 101, "Enter"], [300, 101, "Exit"]],
                      probe_order=[None, "warm", "warm", "cool", "cool", None],
                      head_angle_deg=[0, 25, 25, 25, 25, 0],
                      expression_head_offset_z_m=-0.06, hair_alpha_coverage=[False, True],
                      record_separately=["deformed_mesh", "editable_skin_and_bones", "editable_morph", "editable_animation"]),
    )
    return "Character", solids, volumes, groups, record


def vr():
    route = points((0, 4, 1.6, 2), (60, 5, 1.6, 2), (120, 6, 1.6, 2),
                   (180, 6.5, 1.6, 2), (240, 8, 1.6, 2), (300, 11, 1.6, 2))
    solids = {10: [[0, -0.3, 0, 14, 0, 4]],
              11: [[8, 0, 0.25, 8.25, 3, 0.75], [8, 0, 3.25, 8.25, 3, 3.75],
                   [8, 2.75, 0.75, 8.25, 3, 3.25]],
              12: [[6.1, 1.58, 1.99, 6.12, 1.62, 2.01]],
              13: [[13, 1.5, 1.8, 13.25, 1.7, 2.2]]}
    volumes = [(10, [7, 0, 0, 9, 3, 4])]
    groups = [("Comfort gate", [1], "trigger", "vr.comfort")]
    record = dict(
        route=route,
        edits=[edit(60, 93, "eye_separation_m", 0.064, 0.072),
               edit(120, 93, "near_clip_m", 0.03, 0.2),
               edit(180, 100, "trigger_x_min_max_m", [7, 9], [6.25, 9.75])],
        probes=[probe(60, [5, 1.6, 2], "Per-eye offsets and layer masks"),
                probe(120, [6.11, 1.6, 2], "Near occluder clips in both eye views"),
                probe(180, [6.5, 1.6, 2], "Expanded trigger causes one comfort entry"),
                probe(300, [11, 1.6, 2], "Comfort restores on a single exit")],
        captures=[capture(p["tick"], p["xyz"], [14, 1.6, 2], eye=eye,
                          eye_offset_local_x_m=offset * (0.032 if p["tick"] == 0 else 0.036),
                          near_m=0.03 if p["tick"] < 120 else 0.2, horizontal_fov_deg=65)
                  for p in route for eye, offset in (("left", -1), ("right", 1))],
        bindings=[dict(group=100, key="vr.comfort", accepted_layer=8, ignored_layer=9,
                       effect="vignette", inside_weight=0.35, outside_weight=0)],
        overrides=[dict(target=93, field="receiver_local_comfort_max_weight", value=0.35)],
        failures=[dict(tick=240, inject="Pass a layer-9 local actor through the same gate",
                       expect="No event and no additional comfort application")],
        setup=["Create a stereo rig as logical target 93 with parallel cameras looking along +X and local eye offsets to either side. Start with 0.064 m separation, 65-degree horizontal FOV and a 0.03 m near plane.",
               "Add an auxiliary stereo pair at tick 120 with near 0.03 m for the same-pose control. Put object 12 on layer 9 and object 13 on layer 8. Compare captures with both layers visible, then mask layer 9 and confirm its exclusion.",
               "Bind the comfort group to a vignette for the local layer-8 actor. Walk the listed poses. At tick 180 expand the existing part's X bounds before sampling with the actor at x=6.5.",
               "Repeat the views with an actual headset where available. Record eye transforms, event tick, compositor timing and dropped frames separately from simulated pair captures."],
        expected=dict(vg_edges=[[240, 100, "Enter"], [300, 100, "Exit"]],
                      staged_gate_edges=[[180, 100, "Enter"], [300, 100, "Exit"]],
                      comfort_weights=[0, 0, 0, 0.35, 0.35, 0], ignored_layer_events=0,
                      near_occluder="Visible at the tick-120 control and clipped at near 0.2 m",
                      headset_timing="Collect only from the headset run"),
    )
    return "VR", solids, volumes, groups, record


def check_edges(boxes, groups, record):
    """Check fixed scene occupancy independently of staged receiver changes."""
    active = set()
    edges = []
    for sample in record["route"]:
        xyz = sample["xyz"]
        inside = set()
        for i, (_, parts, _, _) in enumerate(groups):
            for part in parts:
                bounds = boxes[part - 1]["bounds"]
                if all(bounds[k] <= xyz[k] <= bounds[k + 3] for k in range(3)):
                    inside.add(100 + i)
                    break
        edges.extend([sample["tick"], group, "Exit"] for group in sorted(active - inside))
        edges.extend([sample["tick"], group, "Enter"] for group in sorted(inside - active))
        active = inside
    if edges != record["expected"]["vg_edges"]:
        raise ValueError(f"Fixture edges differ: {edges} != {record['expected']['vg_edges']}")


def cases(scene):
    for make in (outdoor, night, underwater, character, vr):
        name, solids, volumes, groups, record = make()
        boxes = [dict(owner=owner, part=str(i), bounds=bounds)
                 for i, (owner, bounds) in enumerate(volumes, 1)]
        check_edges(boxes, groups, record)
        yield make.__name__, scene(name, solids, boxes, groups), record
