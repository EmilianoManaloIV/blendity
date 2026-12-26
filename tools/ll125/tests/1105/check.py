# SPDX-License-Identifier: GPL-2.0-or-later
"""Check the actual return expressions against both forward axis maps without an editor."""
import ast
import math
import random
import re
from pathlib import Path

root = Path(__file__).resolve().parents[4]
private = root / "bridges/unreal/BlendityLiveLink/Source/BlendityLiveLink/Private"
header = (private / "BlendityLinkSnapshot.h").read_text()
adapter = (private / "BlendityLinkSnapshot.cpp").read_text()
sender = (root / "src/editor/livelink.cpp").read_text()
protocol = (private / "BlendityLinkProtocol.cpp").read_text()
assert "-t.position.x, t.position.y, t.position.z, t.rotation.x, -t.rotation.y, -t.rotation.z" in sender
assert "return {z, -x, y}" in protocol and "return {-z, x, -y, w}" in protocol
expr = re.search(r"return numbers\(\{(.*?)\}\);", header).group(1)
tree = ast.parse(expr, mode="eval")
assert all(isinstance(n, (ast.Expression, ast.Tuple, ast.Name, ast.Load, ast.Constant,
                          ast.BinOp, ast.Mult, ast.Div, ast.UnaryOp, ast.USub)) for n in ast.walk(tree))
program = compile(tree, "<return transform>", "eval")
rng = random.Random(1105)
for _ in range(1000):
    x, y, z, sx, sy, sz = (rng.uniform(-10, 10) for _ in range(6))
    q = [rng.uniform(-1, 1) for _ in range(4)]
    a, b, c, w = [v / math.hypot(*q) for v in q]
    sign = -1 if w < 0 else 1
    unreal = dict(X=z*100, Y=x*100, Z=y*100, Qx=c, Qy=a, Qz=b, W=w, Sx=sz, Sy=sx, Sz=sy, Sign=sign)
    actual = eval(program, {"__builtins__": {}}, unreal)
    expected = x, y, z, sign*a, sign*b, sign*c, sign*w, sx, sy, sz
    assert len(actual) == 10 and all(math.isclose(i, j) for i, j in zip(actual, expected))
for guard in ("!Actor->IsEditorOnly()", "Source.Mesh.Get() != Mesh", "App.Alive(Source.Id) != Actor",
              "Actor->GetLevel() != Source.Level.Get()", "States.Remove(&App)", "Source->Active = false", "Previous.Mesh != Source.Mesh",
              "Previous.Material != Source.Material", "Previous.Part != Source.Part",
              "Source.Before[Base.first] = Previous.Before.at(Base.first)"):
    assert guard in adapter, guard
assert "State.Sources.Empty()" not in adapter and "State.Sources.Remove" not in adapter
print("1000 axis round trips and adapter guard inventory passed")
