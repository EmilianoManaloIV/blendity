"""Compare engine inventories with an independently inspected saved scene."""
import json
import re


def require(condition, message):
    if not condition:
        raise ValueError(message)


def normalized(data):
    rows = data["meshes"]
    require(isinstance(rows, list) and rows, "no linked mesh")
    ids = set()
    for row in rows:
        owner = row["id"]
        require(re.fullmatch("[1-9][0-9]{0,19}", owner) and owner not in ids, "mesh owner")
        ids.add(owner)
        for key in ("geometry", "lighting"):
            require(isinstance(row[key], str) and row[key].strip(), key)
        require(isinstance(row["lods"], list) and row["lods"] and
                all(type(v) is int and v > 0 for v in row["lods"]), "LOD vertices")
        require(isinstance(row["materials"], list) and
                all(isinstance(m, str) and m.strip() for m in row["materials"]), "material")
    result = {"meshes": sorted(rows, key=lambda row: row["id"])}
    for key in ("lights", "groups"):
        values = data[key]
        require(isinstance(values, list) and all(isinstance(v, str) and v for v in values), key)
        result[key] = sorted(values)
    require(len(set(data["groups"])) == len(data["groups"]), "duplicate group")
    return result


def validate_native(plan):
    require("state" not in plan, "choose one inventory format")
    require(set(plan["native"]) == {"meshes", "lights", "groups"}, "native inventory fields")
    expected = normalized(plan["native"])
    require(re.fullmatch("[0-9a-f]{64}", plan["fixture_sha256"]), "saved scene hash")
    owners = plan["owners"]
    require(set(owners) == {row["id"] for row in expected["meshes"]}, "owner coverage")
    require(len(set(owners.values())) == len(owners) and
            all(re.fullmatch(r"v1(/[A-Za-z0-9_-]{1,128}){4}", key)
                for key in owners.values()), "identity map")
    if plan["target"] != "blender":
        require(len(plan["bindings"]) == 1 and plan["bindings"][0] in expected["groups"],
                "choose one local group")
        require(plan["actions"] == plan["bindings"], "expect one bound enter")


def compare(plan, result, nonce):
    require(result["nonce"] == nonce and result["target"] == plan["target"], "launch identity")
    fields = {"metadata", "preview"} if plan["target"] == "blender" else {"group", "events", "floor"}
    require(set(result) == fields | {"target", "nonce", "meshes", "groups", "lights"},
            "unexpected or missing native observations")
    actual = normalized(result)
    expected = normalized(plan["native"])
    for key in expected:
        require(json.dumps(actual[key], sort_keys=True) == json.dumps(expected[key], sort_keys=True),
                f"changed native {key}")
    if plan["target"] == "blender":
        require(result["metadata"] is True and result["preview"] is True, "Blender preview")
    else:
        require(result["group"] == plan["bindings"][0], "wrong group")
        require(result["events"] == ["outside", "unbound", "reset", "enter", "visible",
                                     "exit", "restored"], "visit sequence")
        require(result["floor"] is True, "missing floor collision")
