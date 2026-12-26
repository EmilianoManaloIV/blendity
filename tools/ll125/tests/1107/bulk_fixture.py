# SPDX-License-Identifier: GPL-2.0-or-later
"""Write independent 1074/1073/1076 wire examples into a scratch Godot project."""
import json
import struct
import sys
import zlib
from pathlib import Path

root = Path(__file__).resolve().parents[4]
dest = Path(sys.argv[1])
binding = dict(peer="godot1", session="s1", scene="room")
mask = (1 << 64) - 1


def line(obj):
    return json.dumps(obj, separators=(",", ":")).encode() + b"\n"


def packet(name, feature, rev, owner, body, attachment=b"", bad_crc=False):
    raw = line(dict(binding, t="ll125_" + feature, feature=feature, v=1, version=1,
                    owner=str(owner), revision=str(rev), body=body)) + attachment
    key = "assets/" + str(owner) if feature == "assets" else "atlas"
    with (dest / (name + ".bin")).open("wb") as f:
        for start in range(0, len(raw), 65536):
            block = raw[start:start+65536]
            encoded = bytearray()
            for value in block:
                if encoded and value == encoded[-1] and encoded[-2] < 255:
                    encoded[-2] += 1
                else:
                    encoded.extend((1, value))
            codec = "raw"
            if len(encoded) < len(block):
                block, codec = encoded, "rle"
            f.write(line(dict(binding, t="ll125_chunk", key=key, rev=str(rev),
                              offset=start, total=len(raw), raw=min(65536, len(raw)-start),
                              crc=zlib.crc32(raw) ^ int(bad_crc), codec=codec, bin=len(block))))
            f.write(block)


with (root / "tests/fixtures/livelink_stream.bin").open("rb") as f:
    while True:
        header = json.loads(f.readline())
        mesh = f.read(header.get("bin", 0))
        if header["t"] == "mesh" and header["id"] == 4:
            break
(dest / "cube.glb").write_bytes(mesh)
world = [1,0,0,0, 0,1,0,0, 0,0,1,0, 0,.5,0,1]
surface = dict(version=1, base=[1,1,1], alpha=0, maps=[dict(srgb=True)]*13)
spec = line(dict(ll125_surface=surface, channels=[0])).strip()
create = [dict(id=str(i+1),kind=kind,hex=data.hex()) for i,(kind,data) in
          enumerate([("geometry",mesh),("material",spec),("texture",b"1 1 1\n\xff\x80\x00\xff")])]
body = dict(remove=False, world=world, triggers=False, changed=7, invalidated=0,
            material_keys=["2/3"], ids=["1","2","3"], create=create, retire=[])
packet("invalid_key","assets",1,4,dict(body,material_keys=["2"]))
packet("asset","assets",2,4,body)
packet("reuse","assets",3,7,dict(body,create=[]))
packet("retire_bad","assets",4,7,dict(body,create=[],retire=["2"]))
remove = dict(remove=True,changed=1,invalidated=1,material_keys=[],ids=[],create=[],retire=[])
packet("remove","assets",5,7,remove)
packet("release","assets",6,4,dict(remove,retire=["1","2","3"]))

placement = (0x9E3779B97F4A7C15 + 0x632BE59BD9B4E019) & mask
for value in struct.unpack("<16I",struct.pack("<16f",*world)):
    placement = ((placement ^ value)*1099511628211) & mask
    placement ^= placement >> 29

# Recorded Cube has POSITION, _VERT and triangle indices in separate views.
data = mesh[28+struct.unpack_from("<I",mesh,12)[0]:]
corners = bytearray()
for i,vertex in enumerate(struct.unpack_from("<36I",data,864)):
    xyz = struct.unpack_from("<3f",data,12*vertex)
    src = int(struct.unpack_from("<f",data,768+4*vertex)[0])
    u,v = [(0,0),(.15,0),(0,.15)][i%3]
    corners.extend(struct.pack("<II5f",src,i,-xyz[0],*xyz[1:],.04+(i//3%4)*.25+u,.04+i//12*.25+v))


def atlas(label, rev, stream=corners, lighting=123, bad_crc=False, place=placement, geometry=9):
    pixels = bytearray(96*96*12)
    struct.pack_into("<f",pixels,0,float(rev))
    page = struct.pack("<4sIII32x",b"BAP1",96,96,0)+pixels
    key = 14695981039346656037
    for byte in page:
        key = ((key ^ byte)*1099511628211)&mask
    bab = struct.pack("<4s4Q5f",b"BAB1",key,geometry,place,lighting,16,1,1,0,0)
    header = dict(pages=[dict(id=str(key),size=len(page))], bindings=[dict(owner="4",size=56)],
                  corners=[dict(owner="4",size=len(stream))] if stream else [],clears=[],directLights=[])
    if label in ("preview", "refresh", "changed"):
        header["bindings"].append(dict(owner="7",size=56))
        if stream:
            header["corners"].append(dict(owner="7",size=len(stream)))
        bab = struct.pack("<4s4Q5f",b"BAB1",key,geometry,place,lighting,16,.5,1,0,0)
        bab += struct.pack("<4s4Q5f",b"BAB1",key,geometry,place,lighting,16,.5,1,.5,0)
        stream = stream * 2
    packet(label,"atlas",rev,0,header,page+bab+stream,bad_crc)


atlas("crc",1,bad_crc=True)
atlas("place",2,place=placement^1)
atlas("wrong",3,b"\xff"*4+corners[4:])
atlas("preview",4)
atlas("changed",5,b"",geometry=10)
atlas("refresh",6,b"",lighting=124)
packet("clear","atlas",7,0,dict(pages=[],bindings=[],corners=[],clears=["4","7"],directLights=[]))
atlas("protected",8)
atlas("native",9)
atlas("cancel",10)
