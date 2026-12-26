# SPDX-License-Identifier: GPL-2.0-or-later
"""Check two-scene asset safety inventories across four Live Link receivers."""

import argparse
from collections import defaultdict
from copy import deepcopy
import hashlib
import json
from pathlib import Path
import sys

if __package__:
    from .mesh import digest, fields, json_float, natural, require, string, unique_fields
else:
    from mesh import digest, fields, json_float, natural, require, string, unique_fields


ENGINES = ("unity", "unreal", "godot", "blender")
OWNED_OBJECTS = ("stairs", "lod", "helper", "collider", "volume")
OBJECTS = set(OWNED_OBJECTS) | {"door", "local-child"}
ASSETS = {"oak", "stairs-mesh", "legacy", "local", "ceiling"}
SOURCE = {"room/stairs", "room/ceiling", "hall/door"}
DAY = 86400
EMPTY_SHA = hashlib.sha256(b"").hexdigest()
WINDOWS_RESERVED = {"CON", "PRN", "AUX", "NUL", "CONIN$", "CONOUT$"} | {
    f"{prefix}{digit}" for prefix in ("COM", "LPT") for digit in "123456789¹²³"
}
POLICY_CASES = {
    "protected-restore": ("protected", "restore"),
    "protected-unlink": ("protected", "unlink"),
    "two-way-confirm": ("two_way", "confirm"),
    "two-way-decline": ("two_way", "decline"),
    "automatic-restore": ("restore", "automatic-restore"),
}
RECOVERED_BASELINES = {"restore", "restore-conflict", "expiry-default", "expiry-custom",
                       "expiry-reference", "expiry-edit"}
EVENTS = {
    **{case: {"removed": "local-removal"} for case in POLICY_CASES},
    "source-delete": {"retired": "source-removal", "late": "stale-work"},
    "source-undo": {"retired": "source-removal", "late": "stale-work"},
    "closed-scene": {"closed": "scene-closed"},
    "partial-sync": {"partial": "partial-inventory"},
    "offline-delete": {"offline": "offline-removal", "reconnecting": "partial-inventory"},
    "branch-sync": {"paused": "checkout", "preview": "branch-diff"},
    "branch-rollback": {"paused": "checkout", "failed": "failed-checkout"},
    "legacy": {"scan": "complete-inventory"},
    "duplicate-name": {"scan": "complete-inventory"},
    "duplicate-id": {"scan": "ambiguous-ownership"},
    "engine-rename": {"renamed": "native-rename"},
    "cleanup-permission": {"attempt": "permission-denied"},
    "cleanup-interrupted": {"attempt": "interrupted"},
    "restore": {"attempt": "restore-request"},
    "restore-conflict": {"attempt": "path-conflict"},
    "expiry-default": {"boundary": "retention-tick"},
    "expiry-custom": {"boundary": "retention-tick"},
    "expiry-reference": {"boundary": "retention-tick", "guard": "reference-added"},
    "expiry-edit": {"boundary": "retention-tick", "guard": "asset-edited"},
}
LOCAL_REMOVAL = set(POLICY_CASES) | {"offline-delete"}


def asset_path(path):
    if not string(path) or any(character in path for character in '\\:"<>|?*'):
        return False
    return all(
        part and part not in (".", "..") and not part.endswith((" ", "."))
        and part.split(".")[0].rstrip().upper() not in WINDOWS_RESERVED and all(ord(char) >= 32 for char in part)
        for part in path.split("/")
    )


def read_map(raw, path):
    require(isinstance(raw, dict) and all(asset_path(key) and digest(value)
                                          for key, value in raw.items()),
            f"{path}: expected portable paths and SHA-256 hashes")
    require(len({key.casefold() for key in raw}) == len(raw), f"{path}: ambiguous paths")


def read_scope(scope, path):
    fields(scope, "project destination branch scenes owners", path)
    require(all(string(scope[key]) for key in ("project", "destination", "branch")),
            f"{path}: invalid project, destination or branch")
    for key, names in (("scenes", "hall room"), ("owners", "door stairs floor")):
        values = fields(scope[key], names, f"{path}.{key}")
        require(all(map(string, values.values())) and len(set(values.values())) == len(values),
                f"{path}.{key}: expected distinct stable IDs")


def user(scope, role):
    scene = "hall" if role == "door" else "room"
    return [scope["scenes"][scene], scope["owners"][role]]


def read_assets(assets, scenario, scope, path):
    require(isinstance(assets, dict), f"{path}: expected asset inventory")
    occupied = set()
    native_ids = {}
    for role, asset in assets.items():
        item = f"{path}.{role}"
        fields(asset, "id origin native_id path original_path root sha256 metadata ownership "
                      "users recovered_at", item)
        require(all(string(asset[key]) for key in ("id", "origin", "native_id")) and
                digest(asset["sha256"]) and digest(asset["metadata"]), f"{item}: invalid identity or hash")
        require(asset["ownership"] in ("local", "generated", "unknown"),
                f"{item}: invalid ownership")
        users = asset["users"]
        require(isinstance(users, list) and all(
            pair in [user(scope, role) for role in scope["owners"]] for pair in users
        ) and len({tuple(pair) for pair in users}) == len(users), f"{item}: invalid scene/owner references")
        require(asset_path(asset["path"]) and asset_path(asset["original_path"]),
                f"{item}: invalid relative path")
        recovered_at = asset["recovered_at"]
        require(natural(recovered_at) and (asset["root"], recovered_at > 0) in
                (("content", False), ("recovery", True)), f"{item}: invalid Recovery placement")
        if asset["root"] == "content":
            require(asset["path"] == asset["original_path"], f"{item}: original path differs")
        location = asset["root"], asset["path"].casefold()
        require(location not in occupied, f"{item}: overlapping paths")
        occupied.add(location)
        native_id = asset["native_id"]
        previous = native_ids.get(native_id)
        require(previous is None or
                (scenario == "duplicate-id" and {role, previous} == {"shadow", "stairs-mesh"}),
                f"{item}: unexpected duplicate engine ID")
        native_ids[native_id] = role
    if scenario == "duplicate-id":
        require("shadow" in assets and "stairs-mesh" in assets and
                assets["shadow"]["native_id"] == assets["stairs-mesh"]["native_id"],
                f"{path}: expected ambiguous engine identity")
    require(len({asset["id"] for asset in assets.values()}) == len(assets) or
            (scenario == "duplicate-id" and assets["shadow"]["id"] == assets["stairs-mesh"]["id"]
             and len({asset["id"] for asset in assets.values()}) == len(assets) - 1),
            f"{path}: invalid duplicate asset identity")


def read_snapshot(raw, path, scenario, scope):
    fields(raw, "identity branch receiver_branch revision source objects queued link assets utc "
                "retention_days connection open_scenes inventory signal decision local_event work_revision "
                "branch_ticket sync_approval delta", path)
    require(raw["identity"] == {key: scope[key] for key in ("project", "destination", "scenes", "owners")},
            f"{path}: project, destination or scene/owner identity changed")
    require(string(raw["branch"]) and string(raw["receiver_branch"]) and
            natural(raw["revision"]) and raw["revision"] > 0 and
            natural(raw["utc"]) and raw["utc"] > 0, f"{path}: invalid branch, revision or timestamp")
    require(raw["retention_days"] is None or
            (natural(raw["retention_days"]) and raw["retention_days"] > 0),
            f"{path}: invalid retention setting")
    require(raw["link"] in ("linked", "unlinked"), f"{path}: invalid link state")
    require(all(natural(raw[key]) for key in ("local_event", "work_revision", "branch_ticket")),
            f"{path}: invalid event or ticket")
    read_map(raw["source"], f"{path}.source")
    objects = raw["objects"]
    require(isinstance(objects, dict), f"{path}.objects: expected saved native objects")
    for role, obj in objects.items():
        fields(obj, "native_id metadata bindings", f"{path}.objects.{role}")
        require(string(obj["native_id"]) and digest(obj["metadata"]),
                f"{path}.objects.{role}: invalid native identity or metadata")
    require(len({obj["native_id"] for obj in objects.values()}) == len(objects),
            f"{path}.objects: duplicate native objects")
    require(isinstance(raw["queued"], list) and all(
        natural(revision) and 0 < revision <= raw["revision"] for revision in raw["queued"]
    ) and raw["queued"] == sorted(set(raw["queued"])), f"{path}: invalid queued staircase revisions")
    read_assets(raw["assets"], scenario, scope, f"{path}.assets")
    catalog = {asset["id"] for asset in raw["assets"].values()}
    unreferenced = {asset["id"] for asset in raw["assets"].values()
                    if asset["root"] == "recovery" and not asset["users"]}
    for role, obj in objects.items():
        ids = obj["bindings"]
        require(isinstance(ids, list) and all(map(string, ids)) and ids == sorted(set(ids)),
                f"{path}.objects.{role}: invalid ordered binding IDs")
        require(catalog.issuperset(ids), f"{path}.objects.{role}: bindings missing from catalog")
        require(unreferenced.isdisjoint(ids),
                f"{path}.objects.{role}: native binding contradicts unused Recovery asset")
        if role in scope["owners"]:
            expected = sorted({asset["id"] for asset in raw["assets"].values()
                               if user(scope, role) in asset["users"]})
            require(ids == expected, f"{path}.objects.{role}: native and catalog bindings differ")
    require(all(asset["recovered_at"] <= raw["utc"] for asset in raw["assets"].values()),
            f"{path}: asset recovered in the future")
    return raw


def baseline(before, scope, case, path):
    extra = {"restore-conflict": "conflict", "duplicate-name": "shadow", "duplicate-id": "shadow",
             "legacy": "placeholder"}
    source = SOURCE | ({"room/placeholder"} if case == "legacy" else set())
    require(before["source"].keys() == source and before["objects"].keys() == OBJECTS and
            before["assets"].keys() == ASSETS | ({extra[case]} if case in extra else set()),
            f"{path}: incomplete two-scene fixture")
    require(before["branch"] == before["receiver_branch"] == scope["branch"] and
            before["link"] == "linked" and before["queued"] == [before["revision"]],
            f"{path}: wrong initial branch, link or queued work")
    assets = before["assets"]
    require(assets["local"]["ownership"] == "local" and assets["legacy"]["ownership"] == "unknown"
            and all(assets[role]["ownership"] == "generated"
                    for role in ("oak", "stairs-mesh", "ceiling")), f"{path}: missing fixture ownership")
    for role, asset in assets.items():
        expected = []
        if role in ("local", "oak", "ceiling"):
            expected.append(user(scope, "door"))
        if role in ("oak", "placeholder") or (role == "stairs-mesh" and case not in RECOVERED_BASELINES
                                           and not case.startswith("cleanup-")):
            expected.append(user(scope, "stairs"))
        require(sorted(asset["users"]) == sorted(expected), f"{path}.{role}: wrong fixture users")
        recovered = role == "stairs-mesh" and case in RECOVERED_BASELINES
        require(asset["root"] == ("recovery" if recovered else "content"),
                f"{path}.{role}: wrong initial asset root")
    if case == "legacy":
        blank = assets["placeholder"]
        require(blank["ownership"] == "generated" and blank["sha256"] == EMPTY_SHA and
                before["source"]["room/placeholder"] != EMPTY_SHA,
                f"{path}: expected a proven owned blank and nonempty source")
    if case == "duplicate-name":
        require(assets["shadow"]["path"].split("/")[-1].casefold() ==
                assets["stairs-mesh"]["path"].split("/")[-1].casefold(),
                f"{path}: expected reused filename in two locations")
    if case == "restore-conflict":
        require(assets["conflict"]["ownership"] == "local" and
                assets["conflict"]["path"].casefold() == assets["stairs-mesh"]["original_path"].casefold(),
                f"{path}: expected a local file at the original path")


def without_stairs(snapshot):
    for role in OWNED_OBJECTS:
        del snapshot["objects"][role]


def recover(expected, actual, path):
    wanted = expected["assets"]["stairs-mesh"]
    candidate = actual["assets"].get("stairs-mesh")
    require(candidate is not None and candidate["root"] == "recovery" and
            candidate["recovered_at"] == actual["utc"], f"{path}: unused staircase file must move to Recovery")
    wanted.update(root="recovery", path=candidate["path"], recovered_at=candidate["recovered_at"])


def retire(before, actual, scope, path, *, recover_file=True):
    expected = deepcopy(before)
    without_stairs(expected)
    del expected["source"]["room/stairs"]
    expected["queued"] = []
    for asset in expected["assets"].values():
        if user(scope, "stairs") in asset["users"]:
            asset["users"].remove(user(scope, "stairs"))
    require(actual["revision"] > before["revision"], f"{path}: missing new source revision")
    expected["revision"] = actual["revision"]
    if recover_file:
        recover(expected, actual, path)
    return expected


def branch_delta(old, new):
    return {"additions": sorted(new.keys() - old.keys()),
            "changes": sorted(key for key in old.keys() & new.keys() if old[key] != new[key]),
            "deletions": sorted(old.keys() - new.keys())}


def asset_payload(snapshot):
    """Ignore phase annotations and sort unordered catalog users."""
    body = deepcopy(snapshot)
    for key in ("signal", "decision", "local_event", "work_revision", "branch_ticket", "sync_approval", "delta",
                "utc", "retention_days", "connection", "open_scenes", "inventory"):
        del body[key]
    for asset in body["assets"].values():
        asset["users"].sort()
    return body


def match(expected, actual, path):
    expected = asset_payload(expected)
    actual = asset_payload(actual)
    mismatches = [key for key in expected if expected[key] != actual[key]]
    require(not mismatches, f"{path}: inconsistent inventory fields: {', '.join(mismatches)}")


def check_expiry(case, phases, expected, scope, path):
    before, after = phases["before"], phases["after"]
    candidate = before["assets"]["stairs-mesh"]
    days = before["retention_days"] or 7
    cutoff = candidate["recovered_at"] + days * DAY
    boundary = phases["boundary"]
    require((case == "expiry-custom" and before["retention_days"] not in (None, 7) or
             case != "expiry-custom" and before["retention_days"] is None) and
            boundary["utc"] == cutoff - 1 and after["utc"] == cutoff,
            f"{path}: wrong retention setting or boundary timestamps")
    if case == "expiry-reference":
        asset = expected["assets"]["stairs-mesh"]
        asset["users"] = [user(scope, "door")]
        expected["objects"]["door"]["bindings"].append(asset["id"])
        expected["objects"]["door"]["bindings"].sort()
    elif case == "expiry-edit":
        edited_hash = phases["guard"]["assets"].get("stairs-mesh", {}).get("sha256")
        require(digest(edited_hash) and edited_hash != candidate["sha256"],
                f"{path}: expected freshly edited bytes before expiry")
        expected["assets"]["stairs-mesh"]["sha256"] = edited_hash
    else:
        del expected["assets"]["stairs-mesh"]
        return
    require(phases["guard"]["utc"] == cutoff - 1, f"{path}: missing last-minute guard observation")
    match(expected, phases["guard"], f"{path}.guard")


def check_row(row, case, path):
    scope = row["scope"]
    read_scope(scope, f"{path}.scope")
    policy, decision = POLICY_CASES.get(case, ("protected", None))
    require(row["policy"] == policy, f"{path}: wrong deletion policy")
    events = EVENTS[case]
    raw = fields(row["phases"], " ".join(("before", *events, "after", "reopen")), path)
    phases = {name: read_snapshot(raw[name], f"{path}.{name}", case, scope)
              for name in ("before", *events, "after", "reopen")}
    before, after = phases["before"], phases["after"]
    baseline(before, scope, case, f"{path}.before")
    timestamps = [phase["utc"] for phase in phases.values()]
    require(timestamps == sorted(timestamps), f"{path}: evidence timestamp order differs")

    local_event = phases[next(iter(events))]["local_event"] if case in LOCAL_REMOVAL else 0
    ticket = phases["paused"]["branch_ticket"] if case.startswith("branch-") else 0
    require((case not in LOCAL_REMOVAL or local_event > 0) and
            (not case.startswith("branch-") or ticket > 0), f"{path}: missing native event or ticket")
    for name, phase in phases.items():
        if name == "closed":
            open_scenes = [scope["scenes"]["hall"]]
        else:
            open_scenes = sorted(scope["scenes"].values())
        if name == "offline":
            connection, inventory = "offline", "unavailable"
        elif name in ("paused", "failed", "preview"):
            connection, inventory = "paused", "unavailable"
        elif name in ("partial", "closed", "reconnecting"):
            connection, inventory = "connected", "partial"
        else:
            connection, inventory = "connected", "complete"
        require((phase["connection"], phase["open_scenes"], phase["inventory"]) ==
                (connection, open_scenes, inventory), f"{path}.{name}: wrong observed scope")
        current_decision = decision if name == "after" else None
        if case == "offline-delete" and name == "after":
            current_decision = "restore"
        require(phase["signal"] == events.get(name, "complete-inventory") and
                phase["decision"] == current_decision and
                phase["local_event"] == (local_event if name != "before" else 0) and
                phase["work_revision"] == (before["revision"] if name == "late" else 0) and
                phase["branch_ticket"] == (ticket if name != "before" else 0) and
                phase["retention_days"] == before["retention_days"],
                f"{path}.{name}: contradictory phase context")
        if name == "after" and case == "branch-sync":
            require(string(phase["sync_approval"]), f"{path}.{name}: missing explicit Sync action")
        else:
            require(phase["sync_approval"] is None, f"{path}.{name}: unexpected Sync approval")
        if name != "preview":
            require(phase["delta"] is None, f"{path}.{name}: unexpected branch diff")

    expected = deepcopy(before)
    if case in LOCAL_REMOVAL:
        removed = deepcopy(before)
        without_stairs(removed)
        for name in events:
            match(removed, phases[name], f"{path}.{name}")
        if case == "two-way-confirm":
            expected = retire(before, after, scope, path)
        elif case in ("protected-unlink", "two-way-decline"):
            expected = removed
            if case == "protected-unlink":
                expected["link"] = "unlinked"
    elif case in ("source-delete", "source-undo"):
        retired = retire(before, phases["retired"], scope, path)
        match(retired, phases["retired"], f"{path}.retired")
        match(retired, phases["late"], f"{path}.late")
        if case == "source-delete":
            expected = retired
        else:
            require(after["revision"] > retired["revision"], f"{path}: missing authoritative Undo revision")
            expected.update(revision=after["revision"], queued=[])
    elif case == "branch-sync":
        preview = phases["preview"]
        target = preview["branch"]
        delta = branch_delta(before["source"], preview["source"])
        require(target != before["branch"] and delta == {
            "additions": ["room/floor"], "changes": ["room/ceiling"], "deletions": ["room/stairs"],
        } and preview["delta"] == delta, f"{path}: paused diff disagrees with checkout inventory")
        paused = deepcopy(before)
        paused["queued"] = []
        match(paused, phases["paused"], f"{path}.paused")
        paused.update(source=preview["source"], branch=target)
        match(paused, preview, f"{path}.preview")
        expected = retire(before, after, scope, path, recover_file=False)
        expected.update(source=preview["source"], branch=target, receiver_branch=target)
        updated = after["assets"].get("ceiling", {})
        new = after["assets"].get("floor", {})
        floor = after["objects"].get("floor")
        require(updated.get("sha256") == preview["source"]["room/ceiling"] !=
                before["assets"]["ceiling"]["sha256"] and
                new.get("sha256") == preview["source"]["room/floor"] and
                new["ownership"] == "generated" and new["root"] == "content" and
                new["users"] == [user(scope, "floor")] and floor is not None,
                f"{path}: explicit sync missed checked-out file bytes or floor binding")
        expected["objects"]["floor"] = floor
        expected["assets"]["ceiling"]["sha256"] = updated["sha256"]
        expected["assets"]["floor"] = new
    elif case == "branch-rollback":
        expected["queued"] = []
        for name in events:
            match(expected, phases[name], f"{path}.{name}")
    elif case == "engine-rename":
        moved = phases["renamed"]["assets"].get("oak", {}).get("path")
        require(asset_path(moved) and moved.casefold() != before["assets"]["oak"]["path"].casefold(),
                f"{path}: expected a real rename")
        expected["assets"]["oak"].update(path=moved, original_path=moved)
        match(expected, phases["renamed"], f"{path}.renamed")
    else:
        for name in events.keys() - {"guard"}:
            match(before, phases[name], f"{path}.{name}")
        if case == "restore":
            asset = expected["assets"]["stairs-mesh"]
            asset.update(path=asset["original_path"], root="content", recovered_at=0,
                         users=[user(scope, "stairs")])
            expected["objects"]["stairs"]["bindings"].append(asset["id"])
            expected["objects"]["stairs"]["bindings"].sort()
        elif case == "legacy":
            expected["assets"]["placeholder"]["sha256"] = before["source"]["room/placeholder"]
        elif case.startswith("expiry-"):
            check_expiry(case, phases, expected, scope, path)
    match(expected, after, f"{path}.after")
    match(after, phases["reopen"], f"{path}.reopen")
    timeline = {name: (phase["branch"], phase["source"], phase["revision"])
                for name, phase in phases.items()}
    return scope["project"], scope["scenes"], scope["owners"], timeline


def check(capture):
    fields(capture, "version kind fixture candidate rows", "capture")
    require(type(capture["version"]) is int and capture["version"] == 1 and
            capture["kind"] in ("native", "synthetic") and capture["fixture"] == "two-scenes" and
            digest(capture["candidate"], 40), "invalid schema, fixture, evidence kind or candidate")
    rows = capture["rows"]
    require(isinstance(rows, list), "rows: expected receiver observations")
    required = {(mode, engine, case) for mode in ("independent", "simultaneous")
                for engine in ENGINES for case in EVENTS}
    seen = set()
    receivers = set()
    evidence = set()
    independent = set()
    cohorts = defaultdict(dict)
    for index, row in enumerate(rows):
        path = f"rows[{index}]"
        fields(row, "mode engine scenario session receiver_session receiver_version build evidence "
                    "scope policy phases", path)
        key = tuple(row[field] for field in ("mode", "engine", "scenario"))
        require(all(map(string, key)) and key in required and key not in seen,
                f"{path}: unknown or duplicate matrix row")
        mode, engine, case = key
        path += f" ({'/'.join(key)})"
        require(all(string(row[field]) for field in ("session", "receiver_session", "receiver_version",
                    "evidence")) and digest(row["build"]), f"{path}: missing native provenance")
        session, receiver, locator = (row[key] for key in ("session", "receiver_session", "evidence"))
        require(receiver not in receivers and locator not in evidence,
                f"{path}: duplicate receiver session or evidence locator")
        receivers.add(receiver)
        evidence.add(locator)
        signature = check_row(row, case, path)
        if mode == "independent":
            require(session not in independent, f"{path}: independent sender session was reused")
            independent.add(session)
        else:
            require(engine not in cohorts[session], f"{path}: duplicate engine in simultaneous session")
            cohorts[session][engine] = (case, signature, row["scope"]["destination"])
        seen.add(key)
    require(not (independent & cohorts.keys()), "independent and simultaneous sender sessions overlap")
    for session, members in cohorts.items():
        require(members.keys() == set(ENGINES), f"{session}: missing simultaneous receivers")
        references = list(members.values())
        require(all(item[:2] == references[0][:2] for item in references) and
                len({item[2] for item in references}) == len(ENGINES),
                f"{session}: simultaneous source inventories or destination identities disagree")
    missing = required - seen
    require(not missing, f"missing asset matrix rows ({len(missing)}): "
                         f"{', '.join('/'.join(key) for key in sorted(missing)[:8])}")


def fixture_hash(label):
    return hashlib.sha256(label.encode("utf-8")).hexdigest()


def fixture_asset(engine, role, ownership, path, users):
    return {"id": role, "origin": f"origin-{role}", "native_id": f"{engine}-{role}", "path": path,
            "original_path": path, "root": "content", "sha256": fixture_hash(role),
            "metadata": fixture_hash(f"{engine} {role} metadata"), "ownership": ownership,
            "users": users, "recovered_at": 0}


def fixture_object(engine, role, bindings=()):
    return {"native_id": f"{engine}-object-{role}", "metadata": fixture_hash(f"{engine} {role}"),
            "bindings": sorted(bindings)}


def fixture_row(mode, engine, case, index):
    scope = {"project": f"project-{case}", "destination": f"{engine}-project",
             "branch": "refs/heads/main", "scenes": {"hall": "hall", "room": "room"},
             "owners": {"door": "door", "stairs": "stairs", "floor": "floor"}}
    door, stairs, floor = (user(scope, role) for role in ("door", "stairs", "floor"))
    assets = {
        "oak": fixture_asset(engine, "oak", "generated", "Textures/Oak.png", [door, stairs]),
        "local": fixture_asset(engine, "local", "local", "Artist/Oak.png", [door]),
        "legacy": fixture_asset(engine, "legacy", "unknown", "Legacy/Generated.png", []),
        "ceiling": fixture_asset(engine, "ceiling", "generated", "Textures/Ceiling.png", [door]),
        "stairs-mesh": fixture_asset(engine, "stairs-mesh", "generated", "Meshes/Stairs.mesh", [stairs]),
    }
    if case == "legacy":
        assets["placeholder"] = fixture_asset(engine, "placeholder", "generated", "Bakes/Blank.map", [stairs])
        assets["placeholder"]["sha256"] = EMPTY_SHA
    candidate = assets["stairs-mesh"]
    if case in RECOVERED_BASELINES or case.startswith("cleanup-"):
        candidate["users"] = []
    if case in RECOVERED_BASELINES:
        candidate.update(root="recovery", path="Drill/Stairs.mesh", recovered_at=100)
    if case == "restore-conflict":
        assets["conflict"] = fixture_asset(engine, "conflict", "local", candidate["original_path"], [])
    if case in ("duplicate-name", "duplicate-id"):
        shadow = fixture_asset(engine, "shadow", "unknown", "Legacy/Stairs.mesh", [])
        if case == "duplicate-id":
            shadow.update(id=candidate["id"], native_id=candidate["native_id"])
        assets["shadow"] = shadow
    objects = {role: fixture_object(engine, role) for role in sorted(OBJECTS)}
    for role in ("door", "stairs"):
        objects[role]["bindings"] = sorted(asset["id"] for asset in assets.values()
                                           if user(scope, role) in asset["users"])
    identity = {key: deepcopy(scope[key]) for key in ("project", "destination", "scenes", "owners")}
    before = {"identity": identity, "branch": scope["branch"], "receiver_branch": scope["branch"],
              "revision": 43, "source": {key: fixture_hash(key) for key in sorted(SOURCE)},
              "objects": objects,
              "queued": [43], "link": "linked", "assets": assets, "utc": 200,
              "retention_days": 2 if case == "expiry-custom" else None,
              "connection": "connected", "open_scenes": sorted(scope["scenes"].values()),
              "inventory": "complete", "signal": "complete-inventory", "decision": None,
              "local_event": 0, "work_revision": 0,
              "branch_ticket": 0, "sync_approval": None, "delta": None}
    if case == "legacy":
        before["source"]["room/placeholder"] = fixture_hash("baked replacement")
    phases = {"before": before, **{name: deepcopy(before) for name in EVENTS[case]}}
    after = deepcopy(before)
    policy, decision = POLICY_CASES.get(case, ("protected", None))
    if case in LOCAL_REMOVAL:
        for name in EVENTS[case]:
            without_stairs(phases[name])
        if case in ("protected-unlink", "two-way-decline"):
            without_stairs(after)
        if case == "protected-unlink":
            after["link"] = "unlinked"
        if case == "offline-delete":
            decision = "restore"

    if case in ("source-delete", "source-undo", "two-way-confirm", "branch-sync"):
        proposed = deepcopy(before)
        proposed.update(revision=44, utc=201)
        proposed["assets"]["stairs-mesh"].update(root="recovery", path="Drill/Stairs.mesh", recovered_at=201)
        retired = retire(before, proposed, scope, case, recover_file=case != "branch-sync")
        retired["utc"] = proposed["utc"]
        if case in ("source-delete", "source-undo"):
            phases["retired"] = deepcopy(retired)
            phases["late"] = deepcopy(retired)
            phases["late"]["work_revision"] = before["revision"]
        after = deepcopy(retired)
        if case == "source-undo":
            after = deepcopy(before)
            after.update(revision=45, queued=[], utc=202)

    if case.startswith("branch-"):
        phases["paused"]["queued"] = []
        if case == "branch-sync":
            preview = phases["preview"]
            preview.update(branch="refs/heads/older", queued=[])
            del preview["source"]["room/stairs"]
            preview["source"].update({"room/ceiling": fixture_hash("older ceiling"),
                                      "room/floor": fixture_hash("floor")})
            preview["delta"] = branch_delta(before["source"], preview["source"])
            after.update(branch=preview["branch"], receiver_branch=preview["branch"],
                         source=dict(preview["source"]), sync_approval="sync-command-7")
            after["assets"]["ceiling"]["sha256"] = preview["source"]["room/ceiling"]
            after["assets"]["floor"] = fixture_asset(engine, "floor", "generated", "Meshes/Floor.mesh", [floor])
            after["objects"]["floor"] = fixture_object(engine, "floor", ["floor"])
        else:
            phases["failed"]["queued"] = []
            after["queued"] = []
        for name in EVENTS[case]:
            phases[name]["branch_ticket"] = 7
        after["branch_ticket"] = 7

    if case == "engine-rename":
        for phase in (phases["renamed"], after):
            phase["assets"]["oak"].update(path="Textures/Renamed Oak.png", original_path="Textures/Renamed Oak.png")
    if case == "restore":
        asset = after["assets"]["stairs-mesh"]
        asset.update(root="content", path=asset["original_path"], recovered_at=0, users=[stairs])
        after["objects"]["stairs"]["bindings"].append(asset["id"])
        after["objects"]["stairs"]["bindings"].sort()
    if case == "legacy":
        after["assets"]["placeholder"]["sha256"] = before["source"]["room/placeholder"]
    if case.startswith("expiry-"):
        cutoff = candidate["recovered_at"] + (before["retention_days"] or 7) * DAY
        phases["boundary"]["utc"] = cutoff - 1
        after["utc"] = cutoff
        if case == "expiry-reference":
            asset = after["assets"]["stairs-mesh"]
            asset["users"] = [door]
            after["objects"]["door"]["bindings"].append(asset["id"])
            after["objects"]["door"]["bindings"].sort()
        elif case == "expiry-edit":
            after["assets"]["stairs-mesh"]["sha256"] = fixture_hash("last-minute edit")
        else:
            del after["assets"]["stairs-mesh"]
        if "guard" in phases:
            phases["guard"] = deepcopy(after)
            phases["guard"]["utc"] = cutoff - 1

    for name, signal in EVENTS[case].items():
        phases[name]["signal"] = signal
    if case == "closed-scene":
        phases["closed"].update(inventory="partial", open_scenes=[scope["scenes"]["hall"]])
    if case == "offline-delete":
        phases["offline"].update(connection="offline", inventory="unavailable")
        phases["reconnecting"]["inventory"] = "partial"
    if case == "partial-sync":
        phases["partial"]["inventory"] = "partial"
    if case.startswith("branch-"):
        for name in EVENTS[case]:
            phases[name].update(connection="paused", inventory="unavailable")
    if case in LOCAL_REMOVAL:
        for name in EVENTS[case]:
            phases[name]["local_event"] = 10
        after["local_event"] = 10
    after["decision"] = decision
    phases["after"] = after
    phases["reopen"] = deepcopy(after)
    phases["reopen"].update(decision=None, sync_approval=None, utc=after["utc"] + 1)
    return {"mode": mode, "engine": engine, "scenario": case, "session": (
               f"isolated-{index}" if mode == "independent" else f"all-{case}"),
            "receiver_session": f"receiver-{index}", "receiver_version": "synthetic",
            "build": fixture_hash(engine), "evidence": f"synthetic-evidence-{index}",
            "scope": scope, "policy": policy, "phases": phases}


def fixture():
    """Generate deterministic, mutable synthetic observations for checker tests."""
    rows = []
    for mode in ("independent", "simultaneous"):
        for engine in ENGINES:
            for case in EVENTS:
                rows.append(fixture_row(mode, engine, case, len(rows)))
    return {"version": 1, "kind": "synthetic", "fixture": "two-scenes", "candidate": "0" * 40, "rows": rows}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("capture", type=Path, nargs="?")
    mode.add_argument("--fixture", action="store_true", help="write synthetic checker data to stdout")
    parser.add_argument("--candidate", help="require native evidence for this full Git SHA")
    args = parser.parse_args()
    if args.candidate is not None and (args.fixture or not digest(args.candidate, 40)):
        parser.error("--candidate requires a capture and a full lowercase Git SHA")
    if args.fixture:
        print(json.dumps(fixture(), separators=(",", ":")))
        return 0
    try:
        capture = json.loads(args.capture.read_text(encoding="utf-8-sig"),
                             object_pairs_hook=unique_fields, parse_float=json_float,
                             parse_constant=json_float)
        check(capture)
        if args.candidate is not None:
            require(capture["kind"] == "native" and capture["candidate"] == args.candidate,
                    "capture: expected native evidence for the requested candidate")
    except (ValueError, OSError, OverflowError, RecursionError) as exc:
        print(exc, file=sys.stderr)
        return 1
    print(f"{capture['kind']} capture passed {len(capture['rows'])} asset safety rows for "
          f"{capture['candidate']}. Verify native capture provenance separately.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
