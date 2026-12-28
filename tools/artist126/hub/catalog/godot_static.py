# SPDX-License-Identifier: GPL-2.0-or-later
"""Static contract check only. No GDScript execution or native receipt."""
import ast
import json
import re
import subprocess
import sys

from run import ROOT


def fields(source, prefix, values):
    # Only the flat dictionary literal subset shared by Python and GDScript.
    literal, = re.findall(re.escape(prefix) + r"(\{[^{}]*\})", source)
    node = ast.parse(literal, mode="eval").body
    if not isinstance(node, ast.Dict):
        raise ValueError(literal)
    result = {}
    for key, value in zip(node.keys, node.values):
        name = ast.literal_eval(key)
        if name in result:
            raise ValueError(f"duplicate {name}")
        result[name] = value.value if isinstance(value, ast.Constant) else values[ast.unparse(value)]
    return result


def check(exe):
    addon = ROOT / "bridges/godot/addons/blendity_livelink"
    client = (addon / "link_client.gd").read_text(encoding="utf-8")
    catalog = (addon / "project_catalog.gd").read_text(encoding="utf-8")
    args = ["godot-a", "socket-1", "two_way", "10"]
    hello = json.dumps({"t": "client", "ll125": "1|godot-a|ready|recovery126=1",
                        "pair126": "/".join(token * 32 for token in "abc")}) + "\n"
    frames = subprocess.check_output([exe, "emit", *args], input=hello.encode())
    session, _, inventory = map(json.loads, frames.splitlines())
    binding = fields(client, "binding = ", {"peer_id": args[0], "j.scene": session["scene"],
                                             "j.session": session["session"]})
    ready = binding | fields(catalog, "ready = client.binding.merged(", {
        "j.project": inventory["project"], "j.branch": inventory["branch"],
        "j.revision": inventory["revision"], "destination": "scratch"})
    replies = [ready]
    prefix = "removal.ready.merged("
    for action in ("reverse", "cancel"):
        line, = [s for s in client.splitlines() if prefix in s and f'"{action}"' in s]
        # Dictionary.merged defaults to keeping existing keys, including action.
        if not re.search(re.escape(prefix) + r"\{[^{}]*\}\s*,\s*true\s*\)", line):
            raise ValueError(f"{action} must override the ready action")
        replies.append(ready | fields(line, prefix, {"removal.owner": inventory["objects"][0],
                                                       "removal.event": "1"}))
    data = "".join(json.dumps(reply) + "\n" for reply in replies)
    subprocess.run([exe, "reverse", *args], input=(hello + data).encode(), check=True)
    print("Godot static dictionary shapes passed (synthetic replies only, GDScript skipped)")


if __name__ == "__main__":
    check(sys.argv[1])
