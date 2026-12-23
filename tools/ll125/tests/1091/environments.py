# SPDX-License-Identifier: GPL-2.0-or-later
"""Extract captured environment sequences without decoding or rewriting the wire bytes."""
import collections
import hashlib
import json
from pathlib import Path
import sys


def extract(root, out):
    audit = json.loads((root / "audit.json").read_text())
    counts = collections.Counter()
    out.mkdir(parents=True, exist_ok=False)
    for scene, results in audit["cases"].items():
        paths = sorted((root / "wire" / scene).glob("*.bin"))
        assert sum(path.stem.split("-")[0] == "unity" for path in paths) == 1, scene
        for path in paths:
            app = path.stem.split("-")[0]
            with path.open("rb") as stream:
                frames = []
                while line := stream.readline():
                    data = json.loads(line)
                    stream.seek(data.get("bin", 0), 1)
                    if data["t"] in ("ll125", "world") or (
                            data["t"] == "ll125_lights" and data["body"]["type"] == "environment"):
                        assert "bin" not in data
                        frames.append((data, line))
            env, = (j for j, _ in frames if j["t"] == "ll125_lights")
            receipts = map(json.loads, path.with_suffix(".returns").read_text().splitlines())
            reply, = (r for r in receipts if all(r.get(k) == env[k] for k in
                      ("feature", "peer", "scene", "session", "owner", "revision")))
            assert results[app]["receipts"]["environment/" + reply["status"]] > 0
            counts[app, reply["status"], env["body"]["mode"], env["body"]["hdri_asset"]] += 1
            if app == "unity":
                assert [j["t"] for j, _ in frames] == ["world", "ll125", "ll125_lights"]
                payload = b"".join(raw for _, raw in frames)
                (out / (scene + ".wire")).write_bytes(payload)
                print(scene, hashlib.sha256(payload).hexdigest())
    print(audit["revision"], counts)


if __name__ == "__main__":
    extract(Path(sys.argv[1]), Path(sys.argv[2]))
