# SPDX-License-Identifier: GPL-2.0-or-later
"""Generate independent sender-format wire fixtures for the isolated editor test."""
from pathlib import Path
import itertools
import json
import struct
import sys
import zlib

out = Path(sys.argv[1]) / "Saved/JoinedBulk"
out.mkdir(parents=True, exist_ok=True)
binding = dict(peer="unreal", scene="room", session="session")
world = [int(i % 5 == 0) for i in range(16)]


def line(**msg):
    return json.dumps(msg, separators=(",", ":")).encode() + b"\n"


def payload(records):
    return b"".join(line(**m, bin=len(b)) + b for m, b in records)


def chunk(key, rev, data, *, corrupt=False, partial=False):
    packets = []
    for start in range(0, len(data), 512):
        raw = data[start:start+512]
        runs = [(byte, len(list(group))) for byte, group in itertools.groupby(raw)]
        packed = b"".join(bytes((min(n-i, 255), byte)) for byte, n in runs for i in range(0, n, 255))
        compressed = len(packed) < len(raw)
        meta = dict(t="ll125_chunk", **binding, key=key, rev=str(rev), offset=start,
                    total=len(data), raw=len(raw), codec="rle" if compressed else "raw",
                    crc=zlib.crc32(data) ^ int(corrupt))
        packets.append((meta, packed if compressed else raw))
    return payload(packets[:1] if partial else packets)


def mesh():
    binary = struct.pack("<18f3I", 0,0,0, -1,0,0, 0,1,0, *([0,0,1]*3), 0,1,2)
    doc = line(meshes=[dict(primitives=[dict(attributes=dict(POSITION=0, NORMAL=1), indices=2)])],
               bufferViews=[dict(byteOffset=n) for n in (0,36,72)],
               accessors=[dict(type=t, count=3, componentType=c, bufferView=i)
                          for i,(t,c) in enumerate([("VEC3",5126),("VEC3",5126),("SCALAR",5125)])])
    doc += b" " * (-len(doc) % 4)
    return (struct.pack("<4s4I", b"glTF", 2, 28+len(doc)+len(binary), len(doc), 0x4e4f534a) +
            doc + struct.pack("<II", len(binary), 0x004e4942) + binary)


glb = mesh()
init = line(t="ll125", v=1, ready=True, **binding) + line(t="sync")
for owner in (42, 43):
    init += line(t="object", id=owner, kind="mesh", name="Bulk"+str(owner), materials=[1],
                 position=[0,0,0], rotation=[0,0,0,1], scale=[1,1,1])
    init += line(t="mesh", id=owner, bin=len(glb)) + glb
init += line(t="sync_end")
template = line(ll125_surface=dict(version=1, alpha=0, double_sided=False, cutoff=.5, opacity=1,
                base=[1,1,1], emission=[0,0,0], emission_strength=1, metallic=0, roughness=.5,
                maps=[dict(scale=[1,1], offset=[0,0], srgb=True, component=0, uv=0, radians=0)]), channels=[0])
assets = [dict(id=str(i), kind=kind, hex=data.hex()) for i,(kind,data) in enumerate([
    ("geometry", glb), ("material", template), ("texture", b"1 1 1\n\xff\x80\x20\xff")],1)]


def transfer(feature, owner, rev, body, binary=b"", **flags):
    raw = line(t="ll125_"+feature, feature=feature, v=1, version=1, **binding, owner=str(owner),
               revision=str(rev), body=body) + binary
    return chunk("atlas" if not owner else "assets/"+str(owner), rev, raw, **flags)


def assignment(owner, rev, create, **flags):
    return transfer("assets", owner, rev, dict(remove=False, world=world, triggers=False,
                    ids=["1","2","3"], material_keys=["2/3"], create=create, retire=[]), **flags)


def retire(owner, rev, handles):
    return transfer("assets",owner,rev,dict(remove=True, ids=[], material_keys=[], create=[], retire=handles))


def atlas(rev, *, bad=False, stale=False, resend=True):
    mask = 2**64-1
    page = struct.pack("<4sIII4Q",b"BAP1",8,8,0,0,0,0,0) + struct.pack("<3f",rev,0,0)*64
    digest = 14695981039346656037
    for byte in page:
        digest = ((digest ^ byte)*1099511628211) & mask
    placement = (0x9E3779B97F4A7C15 + 0x632BE59BD9B4E019) & mask
    for v in world:
        placement = ((placement ^ struct.unpack("<I",struct.pack("<f",v))[0])*1099511628211) & mask
        placement ^= placement >> 29
    if rev == 1:
        global replace_page
        replace_page = transfer("atlas", 0, 2, dict(pages=[dict(id=str(digest), size=3)],
            bindings=[], corners=[], clears=[], directLights=[]), b"bad")
    bind = struct.pack("<4s4Q5f",b"BAB1",digest,11,placement+int(stale),13,16,1,1,0,0)
    corners = b"".join(struct.pack("<II5f",i,i,x,y,0,2 if bad else .1+x*.8,.1+y*.8)
                       for i,(x,y) in enumerate([(0,0),(1,0),(0,1)])) if resend else b""
    body = dict(pages=[dict(id=str(digest),size=len(page))], bindings=[dict(owner="42",size=56)],
                corners=[dict(owner="42",size=len(corners))] if resend else [], clears=[], directLights=[])
    return transfer("atlas",0,rev,body,page+bind+corners)


cases = dict(init=init, partial=assignment(42,1,assets,partial=True), badcrc=assignment(42,2,assets,corrupt=True),
             create=assignment(42,3,assets), shared=assignment(43,4,[]), early=retire(43,5,["1"]),
             release=retire(43,6,[]), atlas=atlas(1), baduv=atlas(2,bad=True), stale=atlas(3,stale=True),
             update=atlas(4,resend=False), clear=transfer("atlas",0,6,dict(pages=[],bindings=[],corners=[],
             clears=["42"],directLights=[])), retire=retire(42,8,["1","2","3"]))
# Exercise admission and cancellation independently of asset decoding.
def packet(raw=b"x", **changes):
    meta = dict(t="ll125_chunk", **binding, key="assets/42", rev="1", offset=0,
                total=2, raw=1, codec="raw", crc=zlib.crc32(b"xy"))
    meta.update(changes)
    return payload([(meta, raw)])


partial_meta = json.loads(cases["partial"].split(b"\n", 1)[0])
cases.update(
    replacement=replace_page,
    foreign=packet(session="other"),
    unknown=packet(key="unowned/42"),
    oversized=packet(total=65537),
    brokenrun=packet(b"\x00x", codec="rle"),
    gap=packet() + packet(offset=2, total=2),
    cancel=line(t="sync"),
    resume=packet(b"y", rev="1", offset=512, total=partial_meta["total"], crc=partial_meta["crc"]),
    resync=init[init.index(line(t="sync")):],
    wrongowner=chunk("assets/42", 1, line(t="ll125_assets", feature="assets", v=1, version=1,
                     **binding, owner="43", revision="1", body=dict(remove=True, ids=[],
                     material_keys=[], create=[], retire=[]))),
)
world[12] = 1
cases["move"] = line(t="transform", id=42, position=[-1,0,0], rotation=[0,0,0,1], scale=[1,1,1]) + assignment(42,7,[])
cases["rebake"] = atlas(5, resend=False)
for name, data in cases.items():
    (out / (name+".bin")).write_bytes(data)
print("Generated",len(cases),"bulk transfer cases")
