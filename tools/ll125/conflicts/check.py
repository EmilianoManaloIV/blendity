"""Generate logical Live Link inputs and check normalized acceptance observations."""
import argparse
import json
from pathlib import Path

PEERS = ("unity1", "ue1", "godot1", "blender1")
ROOT = "v1/house/room/i1/"


def proposal(peer, sequence, base, *positions):
    changes = []
    for name, x in zip(("wall", "lamp"), positions):
        changes.append(dict(target=ROOT + name, field="transform", base=str(base),
                            value=f"[{x},0,0,0,0,0,1,1,1,1]"))
    return dict(kind="proposal", version=1, project="house", origin=peer,
                sequence=str(sequence), changes=changes)


def scenarios(peer):
    """Each case starts from an isolated revision 7 snapshot."""
    rival = PEERS[(PEERS.index(peer) + 1) % len(PEERS)]
    batch = proposal(peer, 9, 7, 1, 2)
    stale = proposal(rival, 9, 7, 4)
    single = proposal(peer, 9, 7, 1)

    def step(action, result, revision=7, positions=(0, 0), writes=0, packet=None):
        destination = {"reject": (1, 2), "lock_lamp": (1, 2), "key_wall": (1, 0),
                       "local_override": (1, 0), "legacy": (1, 0), "stop": (1, 0)}
        return dict(destination=list(destination.get(action, positions)), action=action,
                    result=result, revision=revision, source=list(positions),
                    writes=writes, packet=packet, echoes=0, unexpected_changes=[])

    race = [
        step("approve", "applied", 8, (1, 2), 2, batch),
        step("race", "conflict", 8, (1, 2), 0, stale),
        step("undo", "restored", 9, (0, 0), 2),
    ]
    cases = {
        "alternate": race + [
            step("source", "synced", 10, (3, 0), 1),
            step("destination", "applied", 11, (5, 0), 1, proposal(peer, 10, 10, 5)),
            step("race_again", "conflict", 11, (5, 0), 0, proposal(rival, 10, 10, 6)),
            step("undo_again", "restored", 12, (3, 0), 1),
        ],
        "recovery": [
            step("drop_ack", "applied", 8, (1, 2), 2, batch),
            step("restart", "restored", 8, (1, 2)),
            step("retry", "duplicate", 8, (1, 2), 0, batch),
        ],
        "independent": [
            step("source", "synced", 8, (3, 0), 1),
            step("lamp", "applied", 9, (3, 2), 1, dict(batch, changes=batch["changes"][1:])),
        ],
        "decline": [step("reject", "rejected", packet=batch)],
        "locked": [step("lock_lamp", "blocked", packet=batch)],
        "keyframe": [step("key_wall", "blocked", packet=single)],
    }
    hierarchy = dict(target=ROOT + "wall", field="hierarchy", base="7",
                     value='{"name":"Door","parent":"v1/house/room/i1/room2"}')
    cases["deleted_parent"] = [step("delete_room2", "blocked", 8,
                                    packet=dict(single, changes=[hierarchy]))]
    for reason in ("local_override", "unsupported_topology", "legacy", "stop"):
        cases[reason] = [step(reason, "suppressed")]
    return cases


def unique(pairs):
    result = dict(pairs)
    if len(result) != len(pairs):
        raise ValueError("duplicate JSON key")
    return result


def compare(expected, actual, path):
    if type(expected) is not type(actual):
        raise ValueError(f"{path}: expected {type(expected).__name__}")
    if isinstance(expected, dict):
        if expected.keys() != actual.keys():
            raise ValueError(f"{path}: differing keys {expected.keys() ^ actual.keys()}")
        for key, value in expected.items():
            compare(value, actual[key], f"{path}.{key}")
    elif isinstance(expected, list):
        if len(expected) != len(actual):
            raise ValueError(f"{path}: expected {len(expected)} entries")
        for i, value in enumerate(expected):
            compare(value, actual[i], f"{path}[{i}]")
    elif expected != actual:
        raise ValueError(f"{path}: expected {expected!r}, saw {actual!r}")


def check(trace):
    if not isinstance(trace, dict) or trace.get("peer") not in PEERS:
        raise ValueError("unknown peer")
    peer = trace["peer"]
    compare(dict(peer=peer, cases=scenarios(peer)), trace, peer)


def export(directory):
    directory.mkdir()
    for peer in PEERS:
        cases = scenarios(peer)
        with (directory / f"{peer}.jsonl").open("w", encoding="utf-8") as stream:
            for steps in cases.values():
                for event in steps:
                    if event["packet"]:
                        print(json.dumps(event["packet"], separators=(",", ":")), file=stream)
        for steps in cases.values():
            for event in steps:
                for key in event.keys() - {"action", "packet"}:
                    event[key] = None
        (directory / f"{peer}.json").write_text(
            json.dumps(dict(peer=peer, cases=cases), indent=2) + "\n", encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("command", choices=("export", "check"))
    parser.add_argument("path", type=Path)
    args = parser.parse_args()
    try:
        if args.command == "export":
            export(args.path)
        else:
            trace = json.loads(args.path.read_text(encoding="utf-8-sig"), object_pairs_hook=unique)
            check(trace)
            print(f"{trace['peer']}: normalized observations match")
    except (ValueError, OSError) as exc:
        parser.error(str(exc))


if __name__ == "__main__":
    main()
