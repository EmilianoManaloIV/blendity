# SPDX-License-Identifier: GPL-2.0-or-later
"""Authored design answers in mm. No mesh or fitter input."""

PROFILE = dict(radius=300, height=1800, side_reserve=20, head_reserve=20,
               max_step=200, max_slope_degrees=30)


def part(mesh, offset=(0, 0, 0), **fields):
    return dict(mesh=mesh, offset=list(offset), **fields)


def route(points, state, reason, **fields):
    return dict(points=points, state=state, reason=reason, **fields)


def line(x, start, end, state, reason, **fields):
    return route([[x, start], [x, end]], state, reason, **fields)


def case(mesh, voids, solids, paths, padding=0, **fields):
    return dict(parts=[part(mesh)], voids=voids, solids=solids, paths=paths,
                padding_mm=padding, **fields)


def doors():
    # Preserve exact classes even when measured distances differ by up to 1 mm.
    cases = {}
    for width, padding, state in [
            (639, 0, "blocked"), (640, 0, "caution"), (641, 0, "clear"),
            (659, 10, "blocked"), (660, 10, "caution"), (661, 10, "clear"),
            (650, 0, "clear"), (650, 10, "blocked"), (580, 0, "blocked"),
            (900, 10, "clear")]:
        mesh = f"door-{width}"
        cases[f"{mesh}-p{padding}"] = case(
            mesh, [[0, 1000, 0]], [[1000, 1000, 0], [-1000, 1000, 0], [0, 2500, 0]],
            [line(0, -1200, 1200, state, "door width",
                  surplus_mm=width - 640 - 2 * padding,
                  physical_overlap_mm=max(0, 600 + 2 * padding - width)),
             line(1000, -1200, 1200, "blocked", "jamb")],
            padding, width_mm=width, cross_section=state)
    return cases


def passages():
    cases = doors()
    for low in (False, True):
        name = "tunnel-low" if low else "tunnel"
        cases[name] = case(
            name, [[0, 1000, 3000], [0, 1900, 2800]] + ([] if low else [[0, 1900, 3000]]),
            [[1000, 1000, 3000], [0, 2300, 3000]] + ([[0, 1790, 3000]] if low else []),
            [line(0, -800, 6800, "blocked" if low else "clear",
                  "80 mm beam at z=3000" if low else "2100 high bore"),
             line(1000, -800, 6800, "blocked", "sidewall")])
    cases["arch"] = case(
        "arch", [[0, 2100, 0], [500, 1000, 0]], [[550, 2000, 0], [-900, 900, 0]],
        [line(0, -1200, 1200, "clear", "crown"),
         line(350, -1200, 1200, "blocked", "pier")])
    cases["cave"] = case(
        "cave", [[900, 1200, 2000], [-900, 1200, 4000], [0, 2000, 3000]],
        [[0, 1000, 2000], [0, 1000, 4000], [0, 2900, 3000]],
        [route([[0, -800], [0, 0], [900, 2000], [-900, 4000], [0, 6000], [0, 6800]],
               "clear", "follow bore"),
         line(0, -800, 6800, "blocked", "rock at first bend")])
    return cases


def elevation():
    cases = {}
    for name, rise in [("stair", 1440), ("stair-high", 1500),
                       ("ramp", 1440), ("ramp-steep", 2240)]:
        steps = name.startswith("stair")
        tops = [rise - (7 - i) * 180 if steps else (2 * i + 1) * rise // 16
                for i in range(8)]
        stations = [[0, 200 + 400 * i] for i in range(8)]
        cases[name] = case(
            name, [[0, y + 100, z] for (_, z), y in zip(stations, tops)],
            [[0, y - 40, z] for (_, z), y in zip(stations, tops)] + [[0, rise - 50, 3800]],
            [route([[0, -800]] + stations + [[0, 4000]],
                   "clear" if rise == 1440 else "blocked",
                   f"first rise {tops[0]} mm" if steps else f"grade {rise}/3200",
                   support_y=[0] + tops + [rise], motion="step" if steps else "tangent")])
    return cases


def objects():
    cases = {}
    legs = [[x, 400, z] for x in (-820, 820) for z in (-420, 420)]
    cases["furniture"] = case(
        "furniture", [[0, 400, 0]], legs + [[0, 770, 0]],
        [line(0, -1300, 1300, "blocked", "tabletop"),
         line(0, -1300, 1300, "clear", "under table", profile=dict(height=600, radius=150)),
         line(1400, -1300, 1300, "clear", "bypass")])
    cases["thin-wall"] = case(
        "thin-wall", [[0, 1300, 0]], [[0, 500, 0], [0, 2200, 0]],
        [line(0, -1000, 1000, "blocked", "sill"), line(2300, -1000, 1000, "clear", "bypass")],
        visual_only=True)
    for name, sign in [("prop", 1), ("prop-mirror", -1)]:
        def plan(x, z):
            return [(4 * sign * x - 3 * z) // 5, (3 * sign * x + 4 * z) // 5]

        def probe(x, z):
            a, b = plan(x, z)
            return [a, 600, b]

        cases[name] = case(
            name, [probe(1000, 1000)], [probe(200, 1000), probe(1000, 200)],
            [route([plan(1000, 2400), plan(1000, 1000)], "clear", "notch"),
             route([plan(1000, 1000), plan(1000, -600)], "blocked", "crossbar")])
    for scale in ([1, 1000], [1000, 1]):
        cases["prop-%d-%d" % tuple(scale)] = dict(cases["prop"], scale=scale)
    cases["nested"] = case("nested", [[0, 1000, 0]], [[750, 1000, 0]], [], geometry_only=True)
    for name in ("sheet", "degenerate"):
        cases[name] = case(name, [], [], [line(0, -1000, 1000, "unknown", "no reliable interior")],
                           invalid=True)
    return cases


def building(cases, width, padding):
    door = f"door-{width}-p{padding}"
    placements = [(door, 0, 0), ("arch", 0, 3000), ("stair", 0, 6000),
                  ("ramp", 3000, 6000)]
    placements.extend(("furniture", x, z) for x in (-3000, 3000) for z in (1200, 4400))
    parts = [part(cases[key]["parts"][0]["mesh"], [x, 0, z]) for key, x, z in placements]
    parts.append(part("connector"))

    def translated(field):
        return [[x + dx, y, z + dz] for key, dx, dz in placements
                for x, y, z in cases[key][field]]

    walk = [[0, -1200], [0, 0], [0, 3000], [0, 6000], [0, 10000],
            [3000, 10000], [3000, 9200], [3000, 6000], [3000, 5500]]
    return dict(parts=parts, padding_mm=padding, voids=translated("voids"),
                solids=translated("solids") + [[1500, 1400, 10000]],
                paths=[route(walk, cases[door]["cross_section"], "door then stairs, landing and ramp",
                             motion="walk", support_y=[0, 0, 0, 0, 1440, 1440, 1440, 0, 0]),
                       line(-3000, 100, 2300, "blocked", "tabletop")],
                lock=dict(part=1, witness=[-900, 900, 3000]))


def answers():
    cases = {**passages(), **elevation(), **objects()}
    for name, width, padding in [("building", 650, 0), ("building-p10", 650, 10),
                                 ("building-wide", 900, 10)]:
        cases[name] = building(cases, width, padding)
    dimensions = regions()
    for case_data in cases.values():
        case_data["regions"] = [dimensions[item["mesh"]] for item in case_data["parts"]]
        if not case_data.get("invalid"):
            case_data["insets_mm"] = dict(empty=25, solid=2 if case_data.get("visual_only") else 5)
    return cases


def regions():
    # Design dimensions are authored independently of the triangulation routines.
    specs = {
        "arch": dict(kind="arch", wall=[3000, 3000, 200], radius=600,
                     spring_y=1600, chords=24, chord_tolerance=3),
        "furniture": dict(kind="table", top=[1800, 60, 1000], underside=740,
                          leg_width=100, leg_centers_x=[-820, 820], leg_centers_z=[-420, 420]),
        "thin-wall": dict(kind="window", wall=[3600, 2600, 12],
                          aperture_x=[-500, 500], aperture_y=[950, 1750]),
        "nested": dict(kind="shell", center=[0, 1000, 0], outer_side=2000, inner_side=1000),
        "cave": dict(kind="loft", outer=[4800, 3200, 6000],
                     centers_xz=[[0, 0], [900, 2000], [-900, 4000], [0, 6000]],
                     aperture_xy=[[-800, 0], [800, 0], [800, 1700], [500, 2300],
                                  [0, 2500], [-500, 2300], [-800, 1700]]),
        "connector": dict(kind="box", minimum=[800, 0, 9200], maximum=[2200, 1440, 10400]),
        "sheet": dict(kind="open", size_xy=[3600, 2600], z=0),
        "degenerate": dict(kind="zero-area"),
    }
    for width in (580, 639, 640, 641, 650, 659, 660, 661, 900):
        specs[f"door-{width}"] = dict(kind="door", wall=[3000, 3000, 200],
                                      aperture=[width, 2100])
    for name in ("tunnel", "tunnel-low"):
        specs[name] = dict(kind="tunnel", outer=[2800, 2600, 6000], bore=[1100, 2100],
                           ceiling_override=[2960, 3040, 1750] if name == "tunnel-low" else [])
    for name, height in [("stair", 1440), ("stair-high", 1500),
                         ("ramp", 1440), ("ramp-steep", 2240)]:
        specs[name] = dict(kind=name.split("-")[0], width=1600, run=3200, rise=height,
                           landing=1200)
        if name.startswith("stair"):
            specs[name].update(tread=400, rises=[height - 1260] + [180] * 7)
    for name in ("prop", "prop-mirror"):
        specs[name] = dict(kind="extrusion", height=1200,
                           footprint_xz=[[0, 0], [1600, 0], [1600, 400], [400, 400],
                                         [400, 1600], [0, 1600]],
                           reflect_x_first=name == "prop-mirror",
                           rotation_xz_numerators=[[4, -3], [3, 4]], denominator=5)
    return specs
