# SPDX-License-Identifier: GPL-2.0-or-later
"""0934 Windows release driver protocol. Run only in a Hub timed window."""
import argparse
import datetime
import hashlib
import json
import math
from pathlib import Path
import platform
import re
import statistics
import subprocess
import sys

PROTOCOL = "ac123-934-v1"
NAMES = ("connected", "taper", "door", "batch")
PLAN = dict(seed=934, warmups=5, measured=30, steps=90, hz=60, padding=0,
            edit_height=1.9, refit_padding=0.05, capsule=[0.2, 1.8], speed=4,
            timer="MSVC steady_clock ns", memory="PeakWorkingSetSize bytes")
SOURCE = Path(__file__).resolve().parents[2] / "tests/ac123/benchmarks/driver.cpp"


def require(ok, message):
    if not ok:
        raise ValueError(message)


def digest(value):
    return hashlib.sha256(json.dumps(value, sort_keys=True, allow_nan=False).encode()).hexdigest()


def sha(path):
    h = hashlib.sha256()
    with Path(path).open("rb") as f:
        for chunk in iter(lambda: f.read(1048576), b""):
            h.update(chunk)
    return h.hexdigest()


def save(path, data):
    with Path(path).open("x", encoding="utf8") as f:
        json.dump(data, f, indent=2, sort_keys=True, allow_nan=False)


def load(path):
    return json.loads(Path(path).read_text(encoding="utf-8-sig"))


def machine():
    cmd = """
    $ErrorActionPreference='Stop'
    $c=Get-CimInstance Win32_ComputerSystem
    [ordered]@{host=$c.Name;ram=$c.TotalPhysicalMemory;threads=$c.NumberOfLogicalProcessors
      cpu=(Get-CimInstance Win32_Processor).Name
      os=(Get-CimInstance Win32_OperatingSystem).Version
      gpu=@(Get-CimInstance Win32_VideoController | Select-Object Name,DriverVersion)
      power=(powercfg /getactivescheme);priority=[string](Get-Process -Id $PID).PriorityClass
    } | ConvertTo-Json -Compress
    """
    observed = json.loads(subprocess.check_output(
        ["powershell.exe", "-NoProfile", "-NonInteractive", "-Command", cmd], timeout=60))
    require(all(observed.values()) and observed["priority"] == "Normal", "host or priority")
    require(all(gpu.get("Name") and gpu.get("DriverVersion") for gpu in observed["gpu"]),
            "GPU identity or driver version missing")
    return observed


def artifacts(c):
    exe = Path(c["driver"])
    return {**{key: sha(c[key]) for key in ("driver", "release", "build_log")},
            "runner": sha(__file__), "source": sha(SOURCE),
            "runtime": {str(p.relative_to(exe.parent)): sha(p) for p in exe.parent.rglob("*")
                        if p.is_file() and (p.suffix.lower() == ".dll" or "shaders" in p.parts)}}


def config(c):
    for key in ("driver", "release", "build_log", "revision", "backend", "compiler",
                "linker", "sdk", "flags", "jolt", "workers", "window_script"):
        require(isinstance(c.get(key), str) and c[key].strip(), "missing " + key)
    require(re.fullmatch("[0-9a-f]{40}", c["revision"]), "revision")
    require(c["backend"] in ("jolt", "reduced"), "backend")
    require(c["workers"].isdigit() and int(c["workers"]) > 0, "workers")
    require((c["jolt"] == "none") == (c["backend"] == "reduced"), "Jolt version")
    require(c.get("configuration") == "Windows-x64-Release", "configuration")
    for key in ("driver", "release", "build_log"):
        require(Path(c[key]).is_absolute(), "absolute " + key)


def invoke(c, name, phase, frozen="", consume=None):
    try:
        p = subprocess.run([c["driver"], name, phase], cwd=Path(c["driver"]).parent,
                           input=frozen + "\n", text=True, capture_output=True, timeout=180)
    except subprocess.TimeoutExpired as e:
        if consume and e.stdout:
            partial = e.stdout.decode(errors="replace") if isinstance(e.stdout, bytes) else e.stdout
            consume(partial.splitlines())
        raise
    if consume:
        consume(p.stdout.splitlines())
    require(p.returncode == 0, f"{name}/{phase} exit {p.returncode}: {p.stderr[-2000:]}")
    return p.stdout.splitlines()


def freeze(c):
    config(c)
    require(platform.system() == "Windows", "Windows only")
    hashes = artifacts(c)
    host = machine()
    models = {}
    for name in NAMES:
        model, = [s[6:] for s in invoke(c, name, "describe") if s.startswith("MODEL ")]
        require(model.startswith(f"{int(c['backend'] == 'jolt')} {name} ") and
                f" workers {c['workers']} qpc " in model and int(model.split("qpc ")[1]) > 0, "wrong backend, model or timer")
        models[name] = model
    data = dict(protocol=PROTOCOL, plan=PLAN, machine=host, build=c, hashes=hashes,
                models=models, model_sha256=digest([models, PLAN]),
                utc=datetime.datetime.now(datetime.timezone.utc).isoformat(), python=sys.version)
    return dict(data, manifest_sha256=digest(data))


def validate(m):
    config(m["build"])
    require(m["protocol"] == PROTOCOL and m["plan"] == PLAN, "protocol")
    require(set(m["models"]) == set(NAMES) and
            digest([m["models"], PLAN]) == m["model_sha256"], "models")
    require(digest({k: v for k, v in m.items() if k != "manifest_sha256"}) ==
            m["manifest_sha256"], "manifest changed")


def cases(m):
    for name in NAMES:
        for phase in ("cold", "warm"):
            yield name, phase
    yield "door", "edit"
    yield "batch", "edit"
    if m["build"]["backend"] == "jolt":
        yield "door", "physics"


def parse(line, index, phase):
    fields, detail = line[4:].split(" #")
    flags, output = detail.split("#")
    sampled, encoded = flags.split(":")
    require(sampled in ("0", "1"), "invalid coverage flag")
    diagnostic = bytes.fromhex(encoded).decode("utf8")
    local, before, peak, parts, ns, *steps = map(int, fields.split())
    require(local == (0 if phase == "cold" else index), "driver iteration")
    return dict(index=index, before_bytes=before, peak_bytes=peak, parts=parts,
                ns=ns, steps_ns=steps, output=output, sampled=sampled == "1", diagnostic=diagnostic)


def validate_refusal(reasons):
    require(isinstance(reasons, list) and len(reasons) == 1 and isinstance(reasons[0], str)
            and reasons[0].strip(), "missing or ambiguous refusal")


def run(m, raw):
    validate(m)
    c = m["build"]

    def verify():
        require(m["python"] == sys.version and artifacts(c) == m["hashes"] and
                machine() == m["machine"], "environment drift")

    with Path(raw).open("x", encoding="utf8") as f:
        def emit(**row):
            print(json.dumps(dict(row, manifest=m["manifest_sha256"])), file=f, flush=True)

        case = "preflight"
        try:
            verify()
            for name in ("connected", "door"):
                control = invoke(c, name, "check", m["models"][name])
                require("CHECK OK" in control, "control")
                if name == "connected":
                    refusal = [line[8:] for line in control if line.startswith("REFUSAL ")]
            validate_refusal(refusal)
            emit(status="controls passed", refusal=refusal)
            for name, phase in cases(m):
                case = name + "/" + phase
                for launch in range(35 if phase == "cold" else 1):
                    verify()
                    rows = []

                    def consume(lines):
                        for line in lines:
                            if line.startswith("ROW "):
                                emit(case=case, **parse(line, launch + len(rows), phase))
                                rows.append(line)

                    invoke(c, name, phase, m["models"][name], consume)
                    require(len(rows) == (1 if phase == "cold" else 35), "incomplete " + case)
            verify()
            emit(status="complete")
        except Exception as e:
            emit(case=case, error=str(e))
            raise


def p95(values):
    return sorted(values)[math.ceil(len(values) * 0.95) - 1]


def summarize(m, rows, log):
    validate(m)
    script = re.escape(m["build"]["window_script"])
    require("TAINT" not in log and "NOT RUN" not in log and
            log.count("WINDOW START") == log.count("WINDOW END") == 1 and
            re.search(r"WINDOW START.*?start " + script + r"\n.*?end " + script +
                      r" exit=0\n.*?WINDOW END.*?locks dropped; taint lines: 0\s*$", log, re.S)
            and not re.search(r" exit=(?!0\b)", log), "invalid window")
    require(rows and all(r.get("manifest") == m["manifest_sha256"] and "error" not in r
                         for r in rows), "failed or mismatched capture")
    require(rows[0].get("status") == "controls passed" and
            rows[-1].get("status") == "complete", "incomplete capture")
    validate_refusal(rows[0].get("refusal"))
    pending = iter(rows[1:-1])
    series = {}
    for name, phase in cases(m):
        case = name + "/" + phase
        group = [next(pending, {}) for _ in range(35)]
        for i, r in enumerate(group):
            require(r.get("case") == case and r.get("index") == i, "missing or duplicate " + case)
            require(0 < r["before_bytes"] <= r["peak_bytes"], "working set")
            require((2 <= r["parts"] <= 32 if name == "taper" else
                     r["parts"] == (300 if name == "batch" else 3)), "parts")
            require(r["output"] == group[0]["output"] and r["output"].count("|") == r["parts"]
                    and r["output"].count("/") == (100 if name == "batch" else 1), "output")
            require(r.get("sampled") is (name == "taper") and isinstance(r.get("diagnostic"), str)
                    and r["diagnostic"] == group[0]["diagnostic"], "coverage or diagnostic mismatch")
            steps = r["steps_ns"]
            if phase == "physics":
                require(len(steps) == 90 and min(steps) > 0 and r["ns"] == 0, "physics steps")
            else:
                require(not steps and r["ns"] > 0, "duration")
        measured = group[5:]
        times = [(statistics.mean(r["steps_ns"]) if phase == "physics" else r["ns"]) / 1e6
                 for r in measured]
        peaks = [r["peak_bytes"] for r in measured]
        first = group[0]
        out = digest([first["output"], first["sampled"], first["diagnostic"]])
        if phase in ("warm", "physics"):
            require(out == series[name + "/cold"]["output_sha256"], "cold mismatch")
        result = dict(sampled=first["sampled"], diagnostic=first["diagnostic"],
                      n=len(times), median_ms=statistics.median(times), p95_ms=p95(times),
                      peak_bytes=max(peaks), parts=group[0]["parts"], output_sha256=out,
                      resolution_ms=1000 / int(m["models"][name].split("qpc ")[1]))
        if phase == "cold":
            result["min_peak_bytes"] = min(peaks)
        if phase == "physics":
            result["replay_mean_ms"] = times
            result["pooled_p95_ms"] = p95([t for r in measured for t in r["steps_ns"]]) / 1e6
            result["replay_p95_ms"] = [p95(r["steps_ns"]) / 1e6 for r in measured]
        series[case] = result
    require(next(pending, None) is None, "extra row")
    return dict(m, series=series, physics="measured" if "door/physics" in series else "unavailable")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="action", required=True)
    for command, fields in [("freeze", "config manifest"), ("run", "manifest raw"),
                            ("summarize", "manifest raw log summary")]:
        sub = commands.add_parser(command)
        for field in fields.split():
            sub.add_argument(field, type=Path)
    a = parser.parse_args()
    if a.action == "freeze":
        save(a.manifest, freeze(load(a.config)))
    elif a.action == "run":
        run(load(a.manifest), a.raw)
    else:
        rows = [json.loads(s) for s in a.raw.read_text(encoding="utf8").splitlines()]
        result = summarize(load(a.manifest), rows, a.log.read_text(encoding="utf8"))
        save(a.summary, dict(result, raw_sha256=sha(a.raw), log_sha256=sha(a.log)))


if __name__ == "__main__":
    main()
