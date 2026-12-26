# SPDX-License-Identifier: GPL-2.0-or-later
"""Reference checkpoints for the five 1.2.4 cases. Coordinates are in metres."""
import math


def helix(step, radius, fraction):
    angle = (step + fraction) * math.radians(13.5)
    return [round(-4 + radius * math.cos(angle), 6), round(.175 * (step+1), 6),
            round(-14 + radius * math.sin(angle), 6)]


def stairs():
    paths = []
    for offset in (-.5, -.3, -.1, .1, .3, .5):
        straight, left, switch, spiral = [], [], [], []
        for i in range(20):
            y = round((i+1)*.175, 3)
            z = round((i+.5)*.35, 3)
            straight.append([26+offset, y, z-8.5])
            spiral.append(helix(i, 1.25+offset, .5))
            if i < 10:
                left.append([-6+offset, y, 11.75+z])
                switch.append([-27.5+offset, y, 1.5+z])
            else:
                # Pinned cc1 upper flights start with a shorter rise above the landing.
                upper = (1.8856, 2.065, 2.2444, 2.42375, 2.6031,
                         2.7825, 2.9619, 3.1413, 3.3206, 3.5)[i-10]
                left.append([-5+z-3.5, upper, 16.25-offset])
                switch.append([-25.5-offset, upper, 8.5-z])
        left.insert(10, [-6+offset, 1.75, 16.25-offset])
        switch[10:10] = [[x, 1.75, 6-offset] for x in (-27.5+offset, -25.5-offset)]
        for owner, points in zip((128, 130, 132, 134), (straight, left, switch, spiral)):
            for direction in (1, -1):
                paths.append(dict(owner=str(owner), direction=direction, xyz=points[::direction]))
    rays = [helix(i, .6+.15*r, .35+.05*j)
            for i in range(20) for r in range(10) for j in range(7)]
    return dict(supportPaths=paths, rayCenters=rays, verticalHalfLength=.01)


def crossings(case, ref):
    festival = case == "festival"
    count = {"northlight": 1, "freight": 48, "festival": 96}[case]
    route, events, winners = [], [], []
    sensors = []
    if case == "northlight":
        members = [["300", o, p] for o, p, trigger in ref["parts"] if trigger]
        centers = [[21.375, 1, -6.125]]
        outside = [21.375, 1, -11]
    else:
        centers = [[-6, 1, 0], [6, 1, 0]]
        if festival:
            centers += [[0, 6, 0], [-6, 1, 0]]
        members = []
        for i, xyz in enumerate(centers):
            group = str(300 + max(0, i-1))
            owner = str(9001+i)
            sensors.append(dict(owner=owner, part="1", center=xyz, half=[1, 1, 1]))
            members.append([group, owner, "1"])
    for i in range(count):
        index = i % len(centers)
        groups = ["300"]
        if festival:
            index = ((i//3) % 2, 2, 3)[i % 3]
            groups = (["300"], ["301"], ["300", "302"])[i % 3]
            winners.append(groups[-1])
        center = centers[index]
        if festival and i % 3 == 0 and index == 0:
            # Enter the west floor without touching the narrower stage.
            center = [-6.75, 1, 0]
        if case != "northlight":
            outside = [center[0], center[1], -2]
        actor = str(400+i)
        for j, xyz in enumerate((outside, center, center, outside)):
            route.append(dict(actor=actor, tick=i*4+j, xyz=xyz))
        for delta, phase in ((1, "Enter"), (3, "Exit")):
            events.extend([4*i+delta, actor, g, phase] for g in groups)
    expected = dict(inventory=ref, members=members, events=events, actions=[], syncEvents=[])
    if festival:
        sensors[-1]["half"][0] = .5
        expected.update(winners=winners, labels=["Floor", "Floor", "Stage"],
                        priorities=[0, 0, 10], restoredAfterExit=True)
    return dict(route=route, sensors=sensors, expected=expected)


def rooms(case, fixture):
    members = sorted([g["id"], box["owner"], box["part"]]
                     for g in fixture["groups"] for box in fixture["boxes"]
                     if box["part"] in g["parts"])
    route = [dict(tick=i, actor="200", xyz=p)
             for i, p in enumerate(fixture["actors"][0]["path"])]
    expected = dict(groups=["100", "101"], actions=[], syncEvents=[])
    data = dict(route=route, expected=expected, sensors=fixture["boxes"])
    if case == "mansion":
        expected.update(fixture["expected"], members=members, bakedOwners=["10", "11"],
                        staleAfterWall=["10"], liveDirectCopies=1)
        return data
    base = sorted(members + [["101", "10", "1"]])
    parts = sorted([b["owner"], b["part"], True] for b in fixture["boxes"])
    states = []
    for i in range(6):
        active = [m for m in base if not (i == 2 and m[0] == "100")
                  and not (i == 3 and m == ["101", "10", "1"])
                  and not (i == 4 and m[1] == "11")]
        states.append(dict(tick=i*60, members=active, groups=expected["groups"],
                           parts=[p for p in parts if i != 4 or p[0] != "11"]))
    expected.update(states=states, independentSolid=True, reconnectDuplicates=0)
    return data


def legacy(case, ref, fixture):
    data = rooms(case, fixture) if ref is None else crossings(case, ref)
    if case == "northlight":
        data.update(stairs=stairs())
        data["expected"].update(doorClear=True, wallBlocked=True, supportHits=48, rayHits=1400)
        setup = ["Group all original triggers in 300. Probe sensor 273 from the south.",
                 "Place point lamp L at [21,2,-3]. Run stair support before editing."]
        edits = ["Move L +1 m X", "Widen opening 60 from 1.75 to 2 m and refresh collision"]
        targets = [[21.375, 1, -2.125], [23, 1, -2.125]]
        checks = ["clear along Z +/-0.6 m", "blocked along Z +/-0.6 m"]
    elif case == "freight":
        setup = ["Create sensors and memberships as listed. Copy part 1 on each owner to z=4 as ungrouped part 2.",
                 "Before rack edits run controlRoute on a separate clock. Sample overlaps without collision response.",
                 "Confirm both ungrouped shapes and north bumper 9 are physically present but send no group callbacks.",
                 "Stage a rack R at [6,0,2]. Bind 300 to lane counter only in bound pass."]
        edits = ["Duplicate R at x=8 and x=10", "Set x=8 instance blue", "Disable 9001 part 1 and repeat"]
        targets = [[-6, 1, 0], [8, 1, 2]]
        checks = ["no more callbacks here", "blue instance retains shared rack mesh"]
        controls = [[-6, 1, 2], [-6, 1, 4], [-6, 1, 6], [6, 1, 6], [6, 1, 4],
                    [6, 1, 2], [0, .375, 11], [0, .375, 11.75], [0, .375, 11]]
        data["controlRoute"] = [dict(tick=i, actor="500", xyz=p) for i, p in enumerate(controls)]
        data["expected"].update(untaggedContacts=0, remainingEdges=48, rackMeshes=1,
                                controlOverlaps=[[1, "9001/2"], [4, "9002/2"], [7, "7/bumper 9"]],
                                controlGroupEvents=[], controlActions=[])
    elif case == "festival":
        setup = ["Create listed sensors. Bind channel gain to 300=.3, 301=.5, 302=.8 by priority.",
                 "Link sensor 9004 to the lifetime of stage 9. Assign stage 9 emissive intensity 2.",
                 "Bake independent local light pages for stages 9 and 30 without shared receivers.",
                 "Record page IDs and validity before each edit. Refresh the dirty stage before unload."]
        edits = ["Raise stage 9 emission to 4",
                 "Unload stage 9 including child 10 and sensor 9004 together, then replay"]
        targets = [[-6, 1, 0], [0, 6, 0], [-14, 2, -6], [0, 2, -6]]
        checks = ["gain .3 after unload", "gain .5 unaffected",
                  "stage 9 lighting stale on emission edit, detached on unload",
                  "stage 30 page and validity unchanged after both edits"]
        data["expected"].update(dirtyStage="9", afterUnloadEdges=192,
                                unloaded=["9", "10", "9004"], unchangedStage="30")
    else:
        setup = ["Keep solid mesh colliders. Bake indirect only on 10 and 11, add live direct lamp at [2,3,2].",
                 "Select A,C,D for Gallery 100 and B for Alarm 101. Reconnect before playback."]
        edits = ["Move owner 10 exterior west wall -0.25 m X, keep sensors fixed"]
        targets = [[2, 2, 2], [6, 2, 2]]
        checks = ["Gallery", "Alarm"]
        if case == "mixed":
            setup += ["Replace analytic boxes by AC2 triggers with same IDs. Also link 10/1 to 101.",
                      "Keep a separate solid floor at [2,0,2]. Pause for all inspectors at each state."]
            edits = ["sync", "hide preview", "disable 100", "enable 100 and disable 101 link to 10/1",
                     "restore link, unlink and delete 11", "restore 11 and its membership"]
            checks = ["solid support at every checkpoint", "Alarm remains enabled"]
    end = data["route"][-1]["tick"]
    data.update(setup=setup, edits=[dict(tick=i*60 if case == "mixed" else end+60*(i+1), operation=e)
                                    for i, e in enumerate(edits)],
                probes=[dict(xyz=p, observe=c) for p, c in zip(targets, checks)],
                bindings=({"northlight": ["300:entry counter"], "freight": ["300:lane counter"],
                           "festival": ["300/301/302:gain"]}.get(case, ["100:gallery", "101:alarm"])),
                overrides=["Lock local matte material on first solid", "Keep manual collider at [32,0,0]"],
                failures=["Interrupt final edit before commit, retain prior state",
                          "Replay previous revision after reconnect, expect no change"])
    target = targets[0]
    data["captures"] = [dict(tick=t, xyz=[target[0], target[1]+.3, target[2]+1.8], target=target)
                        for t in (0, data["edits"][-1]["tick"])]
    return data
