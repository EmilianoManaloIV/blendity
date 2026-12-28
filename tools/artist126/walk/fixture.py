# SPDX-License-Identifier: GPL-2.0-or-later
"""Independent observations for the 1248 capture fixture. See README.md."""
import math

RECEIVERS = ("unity", "unreal", "godot", "blender")
STAGES = ("solo", "simultaneous", "slow", "reconnect", "reopen", "clean_import")
PLAYER = {
    "radius_m": 0.20, "height_m": 1.80, "step_up_m": 0.20,
    "snap_down_m": 0.20, "speed_m_s": 2, "tick_hz": 60,
}
# Count only the gaps between risers. A spiral flight spans at least
# the inner quarter-turn chord, rounded down to whole millimetres.
FLIGHT_DISTANCE_MM = {
    "straight": 9 * 300,
    "l_turn": 2 * 4 * 300,
    "u_turn": 2 * 4 * 300,
    "spiral": 3 * math.isqrt(2 * 1500**2),
}
STAIRS = tuple(FLIGHT_DISTANCE_MM)
MINIMUM_TICKS = {
    stair: math.ceil(distance * PLAYER["tick_hz"] / (1000 * PLAYER["speed_m_s"]))
    for stair, distance in FLIGHT_DISTANCE_MM.items()
}
FIT_MODES = ("adaptive", "continuous", "manual")

# Source component inventories, checked before confirmation, after Apply and Undo.
# Values are collider, rigidbody and generated colliders on the receiver.
DOOR = [0, 0, 0]
PHYSICS_DOOR = [1, 1, 1]
COMPONENTS = {
    "empty": (DOOR, DOOR, DOOR, [], "empty"),
    "locked": (DOOR, DOOR, DOOR, [], "locked"),
    "cancel_mixed": (DOOR, DOOR, DOOR, [], "locked"),
    "apply_mixed_undo": (DOOR, PHYSICS_DOOR, DOOR, ["door"], "locked"),
    "apply_mixed_incompatible": (DOOR, PHYSICS_DOOR, DOOR, ["door"], "incompatible"),
    "duplicate": (PHYSICS_DOOR, PHYSICS_DOOR, PHYSICS_DOOR, [], "duplicate"),
    "regenerate_without_collider": ([0, 1, 0], [0, 1, 0], [0, 1, 0], [], "removed"),
    "regenerate_without_rigidbody": ([1, 0, 1], [1, 0, 1], [1, 0, 1], [], "removed"),
}
PLACEMENT = {
    "new_default": ("blockout", [2, 0, 1.11]),
    "free": ("free", [1.87, 0, 1.11]),
    "blockout_wall": ("blockout", [2, 0, 1.11]),
    "blockout_corner": ("blockout", [2, 0, 2]),
    "blockout_opening": ("blockout", [2, 0, 0.8]),
    "blockout_floor": ("blockout", [1.2, 0, 1.11]),
    "blockout_rotated_scaled": ("blockout", [6.445, 0, -1]),
    "blockout_ctrl": ("blockout", [1.87, 0, 1.11]),
    "editor_off": ("editor", [1.87, 0, 1.11]),
    "editor_grid": ("editor", [1.75, 0, 1.0]),
    "editor_vertex": ("editor", [1.75, 0, 1.25]),
    "editor_edge": ("editor", [1.75, 0, 1.11]),
    "editor_face": ("editor", [1.87, 0, 1.0]),
    "cancel": ("blockout", [1, 0, 1]),
    "reopen_free": ("free", [1.87, 0, 1.11]),
    "reopen_editor": ("editor", [1.87, 0, 1.11]),
}
# A positive probe lies inside a solid or a trigger, with separate channels.
ARCHITECTURE = {
    "sloped_floor": ("primitive", [True, False], [False, False]),
    "pitched_roof": ("primitive", [True, False], [False, False]),
    "narrow_corridor": ("compound", [True, False, True], [False, False, False]),
    "ramp": ("mesh", [True, False], [False, False]),
    "multiple_rooms": ("trigger", [True, False, False], [False, True, False]),
    "compound_65": ("compound", [True, False], [False, False]),
    "no_collider": ("none", [False, False], [False, False]),
}


def component_cases():
    for scene in ("new", "upgraded"):
        for action, (before, after, final, targets, reason) in COMPONENTS.items():
            yield f"components/{scene}/{action}", {
                "before": before, "after": after, "final": final, "applied_targets": targets,
                "reason": reason, "other_targets_unchanged": True, "persisted": final,
            }


def placement_cases():
    for action, (mode, position) in PLACEMENT.items():
        yield f"placement/{action}", {
            "active_mode": mode, "source_m": position, "receiver_m": position,
            "draw_piece_active_mode": mode, "draw_piece_source_m": position,
            "draw_piece_receiver_m": position,
        }


def collision_cases(metadata):
    for name, (shape_kind, solids, triggers) in ARCHITECTURE.items():
        count = {"no_collider": 0, "narrow_corridor": 2, "compound_65": 65}.get(name, 1)
        fields = {
            "method": "metadata" if metadata else "native_query", "shape_kind": shape_kind,
            "owned_count": count, "solid_probes": solids, "trigger_probes": triggers,
        }
        if name == "compound_65" and not metadata:
            fields["physics_step_ns"] = "timing samples"
        yield f"architecture/{name}", fields

    for mode in FIT_MODES:
        for action in ("disable", "remove", "delete"):
            yield f"lifecycle/{mode}/{action}", {
                "source_before": "positive integer", "receiver_before": "positive integer",
                "source_immediate": 0, "receiver_first_sync": 0, "receiver_final": 0,
                "unrelated_unchanged": True, "late_result_discarded": True,
            }


def stair_cases(metadata):
    for stair in STAIRS:
        for fit in ("automatic", "manual"):
            prefix = f"stairs/{stair}/{fit}"
            if metadata:
                yield prefix, {"method": "metadata", "owned_count": "positive integer",
                               "landings_clear": True}
                continue
            for direction in ("up", "down"):
                yield f"{prefix}/{direction}", {
                    "method": "controller", "player": PLAYER, "reached": True,
                    "landing_visits": 4 if stair == "spiral" else 2 if stair == "straight" else 3,
                    "ticks": "positive integer", "snags": 0, "owned_count": "positive integer",
                    "support_gap_m": "support gap", "overhead_clearance_m": "clearance",
                    "physics_step_ns": "timing samples",
                }


def cases(receiver):
    metadata = receiver == "blender"
    return dict((*component_cases(), *placement_cases(), *collision_cases(metadata),
                 *stair_cases(metadata)))
