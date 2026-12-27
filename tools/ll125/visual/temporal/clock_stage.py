# SPDX-License-Identifier: GPL-2.0-or-later
"""Emit diagnostic source overlays outside the checkout. Never patch product files."""
import argparse
import hashlib
import json
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[3]
sys.path.insert(0, str(HERE.parent))
from visual import require
import look_proof
from ll125.visual.pilot import pilot

PATH = "src/render/pathtracer.cpp"
VIEW = "src/editor/render_view.cpp"
PACKAGE = "bridges/unity/com.blendity.livelink/Editor/MansionCapture.cs"
UNITY = "unity/Packages/com.blendity.livelink/Editor/MansionCapture.cs"
SHADER = "unity/Assets/Temporal1409.shader"
HEADER = "tools/ll125/visual/temporal/clock1409.h"


def normalized(path):
    return path.read_bytes().replace(b"\r\n", b"\n")


def replace(source, anchor, new):
    require(source.count(anchor) == 1, "missing or ambiguous temporal probe anchor")
    return source.replace(anchor, new)


def sources():
    include = b'#include "../../tools/ll125/visual/temporal/clock1409.h"\n'
    path = replace(normalized(REPO / PATH), b'#include "pathtracer.h"\n',
                   b'#include "pathtracer.h"\n' + include)
    hit = b"    SurfaceSample s = evaluate_material(*mat, sp);\n"
    path = replace(path, hit, hit + b"    if (clock1409::active) clock1409::shade(s);\n")
    view = replace(normalized(REPO / VIEW), b'#include "editor.h"\n', b'#include "editor.h"\n' + include)
    finish = b"  rendering_ = false;\n  if (!j->traced) {"
    view = replace(view, finish, b"""  rendering_ = false;
  if (!mansion_reference_id_.empty() && !completed_reference_.empty())
    clock1409::probe(final_pt_, {j->eye, normalize(j->forward)}, j->play_time, mansion_reference_id_);
  if (!j->traced) {""")
    bridge = normalized(REPO / PACKAGE)
    anchor = b"            finally { RenderPipelineManager.beginCameraRendering -= AtRender; }\n"
    bridge = replace(bridge, anchor, anchor + b"            ProbeClock1409(folder, id);\n")
    method = b"        (int tick, int micros) SaveMansion(string folder, string id)"
    bridge = replace(bridge, method, normalized(HERE / "ProbeClock.cs.txt") + b"\n" + method)
    return {PATH: path, VIEW: view, HEADER: normalized(REPO / HEADER), UNITY: bridge,
            SHADER: normalized(HERE / "Temporal1409.shader.txt")}


def stamp(revision):
    return dict(version=1, joined=revision, files={key: hashlib.sha256(value).hexdigest()
                for key, value in sources().items()})


def overlay(dest):
    require(dest.is_absolute() and dest.resolve() == dest and REPO not in dest.parents,
            "use a new absolute scratch directory outside the checkout")
    revision = pilot.git("rev-parse", "HEAD")
    check_revision(revision)
    files = sources()
    dest.mkdir()
    for key in (PATH, VIEW, HEADER):
        path = dest / key
        path.parent.mkdir(parents=True, exist_ok=True)
        with path.open("xb") as stream:
            stream.write(files[key])
    check_revision(revision)
    print(json.dumps(stamp(revision), sort_keys=True))


def check_revision(revision):
    require(pilot.git("rev-parse", "HEAD") == revision and not pilot.git("status", "--porcelain"),
            "use clean diagnostic source revision")


def verify(root, revision):
    check_revision(revision)
    expected = stamp(revision)
    for key in (UNITY, SHADER):
        require(look_proof.frozen.digest(root / key) == expected["files"][key], "changed Unity probe")
    manifest = root / "timing.json"
    look_proof.frozen.digest(manifest)
    look_proof.urp.exact(look_proof.collect.verify.read(manifest), expected, "wrong timing stage")
    return expected


def launch():
    original = pilot.stage

    def stage(root, gallery):
        revision = pilot.git("rev-parse", "HEAD")
        check_revision(revision)
        ids = original(root, gallery)
        require(normalized(root / UNITY) == normalized(REPO / PACKAGE), "wrong embedded bridge")
        files = sources()
        with (root / SHADER).open("xb") as stream:
            stream.write(files[SHADER])
        (root / UNITY).write_bytes(files[UNITY])
        pilot.write(root / "timing.json", stamp(revision))
        verify(root, revision)
        return ids

    pilot.stage = stage
    try:
        pilot.main()
    finally:
        pilot.stage = original


if __name__ == "__main__":
    if sys.argv[1:2] == ["--overlay"]:
        parser = argparse.ArgumentParser(description=__doc__)
        parser.add_argument("--overlay", type=Path, required=True)
        overlay(parser.parse_args().overlay)
    else:
        launch()
