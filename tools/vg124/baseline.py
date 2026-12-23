# SPDX-License-Identifier: GPL-2.0-or-later
"""Collect paired 1010 Windows console probes during a Hub-reserved quiet slot."""
import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import platform
import shutil
import statistics
import subprocess
import tempfile

SCENES = ("empty", "no-group", "active", "dense")
BUILDS = ("base", "candidate")
METRICS = ("load_us", "start_us", "update_us", "render_us", "sync_bytes", "peak_bytes", "retained_bytes")
HASHES = {
    "case1-auto.scene": "658ec3cd180f4aa14eeda295dff4a0e24901d742501f0a12ae84cb73bc13b38d",
    "case2-auto.scene": "77f87c19cef8fbe68b079f6661176c02ec74f106b2322e6eb94d01ffa8989236",
}
WARMUPS, REPEATS = 5, 30


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def fixtures(directory):
    for name, expected in HASHES.items():
        if digest(directory / name) != expected:
            raise ValueError(f"changed fixture {name}")


def collect(sample):
    rows = []
    for run in range(-WARMUPS, REPEATS):
        for scene in SCENES:
            for build in (BUILDS[::-1] if run % 2 else BUILDS):
                values = sample(build, scene)
                if not isinstance(values, dict) or values.keys() != set(METRICS):
                    raise ValueError(f"incomplete sample {build} {scene}")
                for key, value in values.items():
                    if (type(value) not in (float, int) or not math.isfinite(value) or value < 0
                            or (key.endswith("_bytes") and type(value) is not int)):
                        raise ValueError(f"invalid {key} for {build} {scene}")
                if run >= 0:
                    rows.append(dict(run=run, scene=scene, build=build, **values))
    return rows


def summarize(rows):
    result = {}
    for build in BUILDS:
        result[build] = {}
        for scene in SCENES:
            group = [r for r in rows if r["build"] == build and r["scene"] == scene]
            if sorted(r["run"] for r in group) != list(range(REPEATS)):
                raise ValueError("missing or duplicate measurement")
            stats = result[build][scene] = {}
            for metric in METRICS:
                values = sorted(r[metric] for r in group)
                stats[metric] = dict(median=statistics.median(values), p95=values[math.ceil(.95 * REPEATS)-1])
    return result


def invoke(exe, runtime, scratch, scene, source=None):
    # Windows searches the executable directory before PATH.
    if exe.parent != runtime and any(exe.parent.glob("*.dll")):
        raise ValueError("put probes in DLL-free directories or the shared runtime")
    with tempfile.TemporaryDirectory(dir=scratch) as tmp:
        env = os.environ.copy()
        env["PATH"] = str(runtime) + os.pathsep + env["PATH"]
        for name in ("PROJECT", "PREFS_DIR", "TEST_DIR", "TRASH", "CACHE_DIR", "AI_DIR"):
            path = Path(tmp) / name
            path.mkdir()
            env["BLENDITY_" + name] = str(path)
        if source:
            local = Path(tmp) / "input.scene"
            shutil.copyfile(source, local)
            expected = HASHES.get(source.name) or digest(source)
            if digest(local) != expected:
                raise ValueError("fixture changed during collection")
        p = subprocess.run([exe, scene], cwd=tmp, env=env, capture_output=True, timeout=90)
        if p.returncode:
            raise RuntimeError((exe, scene, p.returncode, p.stdout[-1024:], p.stderr[-1024:]))
        if source is None:
            shutil.copyfile(Path(tmp) / "input.scene", scratch / "empty.scene")
            return
        line, = [s for s in p.stdout.splitlines() if s.startswith(b"VG124 ")]
        return json.loads(line[6:])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("base", "candidate", "runtime", "fixtures", "out"):
        parser.add_argument("--" + name, type=Path, required=True)
    for name in ("base-rev", "candidate-rev", "compiler", "flags", "hardware", "quiet-slot"):
        parser.add_argument("--" + name, required=True)
    args = parser.parse_args()
    fixtures(args.fixtures)
    exes = {b: getattr(args, b).resolve(strict=True) for b in BUILDS}
    runtime = args.runtime.resolve(strict=True)
    if not runtime.is_dir() or exes["base"].samefile(exes["candidate"]):
        parser.error("need distinct probes and a runtime directory")
    if any(isinstance(value, str) and not value.strip() for value in vars(args).values()):
        parser.error("empty benchmark metadata")
    args.out.mkdir(exist_ok=False)
    scratch = args.out.resolve()
    invoke(exes["base"], runtime, scratch, "make-empty")
    inputs = [scratch / "empty.scene"] + [args.fixtures / name for name in HASHES]
    sources = dict(zip(SCENES, [inputs[0], inputs[1], inputs[1], inputs[2]]))

    def identity():
        return dict(probes={b: digest(p) for b, p in exes.items()},
                    inputs={p.name: digest(p) for p in inputs},
                    dlls={p.name: digest(p) for p in runtime.glob("*.dll")})

    metadata = dict(vars(args), os=platform.platform(), cpu=platform.processor(),
                    warmups=WARMUPS, repeats=REPEATS, hz=60, steps=96, warmup_steps=24,
                    physics="Jolt", renderer="CPU deferred 320x180", hashes=identity())
    rows = collect(lambda b, s: invoke(exes[b], runtime, scratch, s, sources[s]))
    if metadata["hashes"] != identity():
        raise ValueError("changed benchmark inputs")
    report = dict(schema=1, metadata=metadata, rows=rows, summary=summarize(rows))
    (scratch / "baseline.json").write_text(json.dumps(report, indent=2, default=str), encoding="utf8")


if __name__ == "__main__":
    main()
