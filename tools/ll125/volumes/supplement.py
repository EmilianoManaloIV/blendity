# SPDX-License-Identifier: GPL-2.0-or-later
"""Supplemental volume scheduling and sender receipts. No receiver observations."""
import json
import secrets

from check import baseline as vg, exact, read, require

PHASES = {
    "controls": ["mansion", "enabled", "triggerOff", "primitiveOff", "meshOff",
                 "disabled", "disabledReconnect", "restored"],
    "wall": ["before", "reconnected", "refreshed"],
    "legacy": ["legacy"],
    "effects": ["effects", "changed"],
}
RESTART = {"controls": 7, "wall": 2}


def create_plan(folder, revision, binary, write):
    case = folder.name
    session = secrets.token_hex(16)
    reconnect = secrets.token_hex(16) if case in RESTART else ""
    require(session != reconnect, "session collision")
    plan = dict(case=case, revision=revision, binary=binary, phases=PHASES[case],
                session=session, reconnectedSession=reconnect)
    write(folder/"plan.json", plan)
    write(folder/"session.txt", session)
    if reconnect:
        write(folder/"reconnect.txt", reconnect)
    return plan


def verify_sender(folder, plan, sha, write):
    """Check native barriers against the original in-memory schedule before offline launch."""
    exact(read(folder/"plan.json"), plan, "changed plan")
    exact((folder/"done.txt").read_text().strip(), "1", "sender completion")
    rows = [json.loads(line, object_pairs_hook=vg.unique)
            for line in (folder/"sessions.jsonl").read_bytes().splitlines()]
    restart = RESTART.get(plan["case"])
    session = plan["session"]
    snapshots = {}
    accepted = 4
    port = int((folder/"port.txt").read_text())
    previous_bytes = 0

    def consume(tick, event, clients, expected_port):
        require(rows, "missing sender barrier")
        row = rows.pop(0)
        peers = 0 if plan["case"] == "legacy" else clients
        for key, expected in dict(tick=tick, event=event, session=session, clients=clients,
                                  port=expected_port, accepted=accepted, volumePeers=peers).items():
            exact(row[key], expected, key)
        require(type(row["bytes"]) is int and row["bytes"] >= previous_bytes, "byte counter")
        return row["bytes"]

    for tick, phase in enumerate(plan["phases"], 1):
        if tick == restart:
            previous_bytes = consume(tick, "stopped", 0, 0)
            for engine in vg.ENGINES:
                exact((folder/f"{engine}.closed").read_text().strip(), session, engine)
            new_port = int((folder/"port2.txt").read_text())
            require(new_port != port, "reused listener port")
            port = new_port
            session = plan["reconnectedSession"]
            accepted += 4
        require(0 < port <= 65535, "listener port")
        sent = consume(tick, "ready", 4, port)
        if tick in (1, restart):
            require(sent > previous_bytes, "no fresh traffic")
        previous_bytes = sent
        for engine in vg.ENGINES:
            exact((folder/f"{engine}-{tick}.ok").read_text().strip(), session, engine)
        previous_bytes = consume(tick, "ack", 4, port)
        source = folder/f"source-{tick}.scene"
        require(source.stat().st_size > 0, "empty source")
        snapshots[phase] = sha(source)
    require(not rows, "extra sender barrier")
    if plan["case"] == "wall":
        exact(snapshots["before"], snapshots["reconnected"], "wall changed on reconnect")
        require(snapshots["before"] != snapshots["refreshed"], "unchanged wall")
    elif plan["case"] == "effects":
        require(snapshots["effects"] != snapshots["changed"], "unchanged profile")
    elif plan["case"] == "controls":
        require(len(set(list(snapshots.values())[:6])) == 6, "unchanged control")
        exact(snapshots["disabledReconnect"], snapshots["disabled"], "changed during reconnect")
        exact(snapshots["restored"], snapshots["enabled"], "failed to restore controls")
    write(folder/"fixtures.json", snapshots)


def schedule(args, target, binary, launch, sha):
    root = target/"supplement"
    root.mkdir()
    for case in PHASES:
        exact(sha(args.sender), binary, "changed sender")
        launch(args, root/case, binary=binary)
        if case == "wall":
            launch(args, root/case, offline=True)
