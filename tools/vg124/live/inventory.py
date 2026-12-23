"""Read only the hash-pinned round 1006 inputs. This is not a general scene decoder."""
import hashlib
import json
import struct
from collections import Counter
from pathlib import Path


def compound(payload):
    fields = payload.split()
    if fields[0] == "cc1":
        count = int(fields[5])
        if len(fields) != 6 + 15 * count:
            raise ValueError("Unexpected cc1 layout")
        for i in range(6, len(fields), 15):
            if fields[i + 2] != "0":
                raise ValueError("Expected cc1 box")
            yield fields[i], False
    elif fields[0] == "cc2":
        # save.cpp, little-endian. These sensors have empty dependency and
        # options strings, one box and no optional fields or exclusions.
        data = bytes.fromhex(fields[1])
        if len(data) != 160 or struct.unpack_from("<III", data, 40) != (0, 0, 1):
            raise ValueError("Unexpected cc2 sensor layout")
        part, shape = struct.unpack_from("<QI", data, 52)
        if shape != 0 or struct.unpack_from("<I", data, 120)[0] != 1:
            raise ValueError("Expected cc2 trigger box")
        yield str(part), True
    else:
        raise ValueError("Unknown compound encoding")


def references(sources: Path, fixtures: Path):
    manifest = json.loads((fixtures / "manifest.json").read_bytes())["sources"]
    result = {}
    for name in ("Northlight Exchange.scene", "Cross-Dock Freight.scene", "Festival Square.scene"):
        expected = manifest[name]
        raw = (sources / name).read_bytes()
        digest = hashlib.sha256(raw).hexdigest()
        if digest != expected["sha256"]:
            raise ValueError(f"{name} differs from pinned source")
        parts, meshes = [], []
        component = owner = None
        # Names may contain arbitrary bytes. Only decode ASCII structural fields.
        for line in raw.split(b"\n"):
            line = line.strip()
            if line.startswith(b"object "):
                owner = line.split()[1].decode("ascii")
                component = None
            elif line.startswith(b"component ") or line == b"end":
                component = line
            elif component == b"component Collider 1" and line == b"Shape 4":
                meshes.append(owner)
            elif component == b"component CompoundCollider 1" and line.startswith(b'Parts "'):
                for part, trigger in compound(line[7:-1].decode("ascii")):
                    parts.append([owner, part, trigger])
        counts = Counter(row[0] for row in parts)
        triggers = sum(row[2] for row in parts)
        actual = dict(owners=len(counts), triggers=triggers, solids=len(parts)-triggers,
                      meshes=len(meshes), sha256=digest)
        if (actual != expected or len(set(meshes)) != len(meshes)
                or len({(o, p) for o, p, _ in parts}) != len(parts)):
            raise ValueError(f"{name} unexpected inventory {actual}")
        result[name] = dict(sha256=digest, parts=sorted(parts), meshes=sorted(meshes))
    return result
