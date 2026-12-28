# SPDX-License-Identifier: GPL-2.0-or-later
"""Deterministic capture plan for the Live Link load matrix."""

from itertools import product


DESTINATIONS = ("unity", "unreal", "godot", "blender")
PROFILES = ("balanced", "maximum", "efficient", "custom")
TIERS = ("lower", "higher")
CACHES = ("cold", "warm")
UPLOAD_SOURCE_BYTES = 4096 * 4096 * 4
MIN_UPLOAD_BYTES = 8 * 1024 * 1024
SLOW_INTERVAL_MS = 100

# An action names one expected edit. Native collectors map these to the
# capture's opaque object aliases and logical edit IDs.
WORKLOADS = {
    "empty": [
        ("move", "transform", "Move the single test cube 0.25 m on X."),
    ],
    "room": [
        ("move", "transform", "Move the added test cube 0.25 m on X."),
        ("mesh", "mesh", "Move one wall mesh corner 0.1 m upward."),
        ("material", "material", "Set the ceiling material roughness to 0.6."),
        ("delete", "delete", "Delete the linked staircase."),
    ],
    "architecture": [
        ("move", "transform", "Move the added test cube in the first patterned room 0.25 m on X."),
        ("complex", "complex", "Drag the first room's Blockout wall outward 0.5 m and release."),
    ],
    "upload": [
        ("upload", "texture", "Assign the 4096 x 4096 patterned texture to the ceiling."),
        ("move", "transform", "Move the added test cube 0.25 m on X during the upload."),
        ("mesh", "mesh", "Move one wall mesh corner 0.1 m upward during the upload."),
        ("complex", "complex", "Drag the Blockout wall outward 0.5 m during the upload and release."),
    ],
    "interrupted": [
        ("upload", "texture", "Assign the 4096 x 4096 patterned texture to the ceiling."),
        ("move", "transform", "Move the added test cube 0.25 m on X during the upload."),
        ("complex", "complex", "Drag the Blockout wall outward 0.5 m and release during the upload."),
    ],
}

SETUP = {
    "empty": "Use the patterned-room camera and lighting with only a single test cube.",
    "room": "Use a disposable copy of the shared patterned room fixture (002/089).",
    "architecture": "Tile the room fixture 8 x 8 at 20 m spacing, with distinct object identities.",
    "upload": "Use the patterned room. Use the deterministic 4096 x 4096 RGBA load texture described in the capture guide.",
    "interrupted": "Use the same room and upload as upload. Start a 0.25 m outward wall drag and cancel before the complex action. Confirm restoration before starting the next drag.",
}


def destinations(topology):
    return DESTINATIONS if topology == "all" else (topology,)


def cell_key(row):
    return tuple(row[key] for key in ("profile", "tier", "cache", "workload", "topology", "slow"))


def build_plan():
    cells = []
    for profile, tier, cache, workload in product(PROFILES, TIERS, CACHES, WORKLOADS):
        for topology in (*DESTINATIONS, "all"):
            for slow in (None, *destinations(topology)):
                cells.append(dict(profile=profile, tier=tier, cache=cache, workload=workload,
                                  topology=topology, slow=slow))
    return {
        "v": 1,
        "slow_apply_interval_ms": SLOW_INTERVAL_MS,
        "upload_source_bytes": UPLOAD_SOURCE_BYTES,
        "minimum_upload_payload_bytes": MIN_UPLOAD_BYTES,
        "workloads": {
            name: {
                "setup": SETUP[name] + (" Add one unit test cube beside the entrance."
                                         if name != "empty" else ""),
                "actions": [dict(action=action, kind=kind, instruction=instruction)
                            for action, kind, instruction in actions],
            }
            for name, actions in WORKLOADS.items()
        },
        "cells": cells,
    }
