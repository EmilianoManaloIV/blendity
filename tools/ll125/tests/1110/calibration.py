# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise the arithmetic subset of lighting.gd without running an engine."""
from math import isclose, pi
from pathlib import Path
from textwrap import dedent

source = (Path(__file__).resolve().parents[4] /
          "bridges/godot/addons/blendity_livelink/lighting.gd").read_text()
start = source.index("\tvar axial :=")
end = source.index("\tif not _number(power)", start)
snippet = dedent(source[start:end]).replace("var ", "").replace(": float =", "=")
snippet = snippet.replace(":=", "=").replace("r.intensity", "intensity").replace("r.unit", "unit")
assert "light.light_energy = axial / PI" in source
assert "Light3D.PARAM_INTENSITY, power" in source
cases = [
    # kind, unit, input, axial lux or cd, Godot lux or lm
    (0, 1, 1000, 1000, 1000),
    (1, 2, 100, 100, 400*pi),
    (1, 3, 400*pi, 100, 400*pi),
    (2, 2, 100, 100, 100*pi),
    (3, 3, 100, 100/pi, 100),
    (3, 4, 50, 100, 100*pi),
    (4, 4, 50, 25*pi, 25*pi*pi),
]
for kind, unit, intensity, axial, power in cases:
    scope = dict(kind=kind, unit=unit, intensity=intensity, PI=pi,
                 notes=[], r=dict(width_m=2, height_m=1), __builtins__={"float": float})
    exec(snippet, scope)
    assert isclose(axial, scope["axial"]) and isclose(power, scope["power"])
    assert bool(scope["notes"]) == (kind >= 3)
    if kind == 2:
        assert isclose(scope["axial"] / 2**2, 25)
print("7 arithmetic cases passed, including area warnings and 2 m spot")
