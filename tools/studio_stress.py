# SPDX-License-Identifier: GPL-2.0-or-later
"""Inventory, run or audit reviewed full stress sections. Only 'run' starts native programs."""
import argparse
import json
import math
import os
from pathlib import Path
import platform
import re
import subprocess

from bench_studio import digest
import perf_suite

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "stress/stress_main.cpp"
ALERT = re.compile(r"\b(?:skip(?:ped)?|unavailable|unsupported|failed|failure|error|mismatch|"
                   r"no display|nothing measured|no devices?|no gpu|not available|could not)\b", re.I)


def registry(source):
    # Fail on new syntax instead of silently shrinking the denominator.
    if source.count("T tests[] = ") != 1:
        raise ValueError("missing or ambiguous stress registry")
    body = source.split("T tests[] = ", 1)[1].split(";", 1)[0]
    body = re.sub(r"//[^\n]*|/\*.*?\*/", "", body, flags=re.S).strip()
    entry = r'\{\s*"([a-z0-9_]+)"\s*,\s*\w+\s*\}'
    if not re.fullmatch(r"\{\s*" + entry + r"(?:\s*,\s*" + entry + r")*\s*,?\s*\}", body):
        raise ValueError("unrecognized stress registry")
    names = re.findall(entry, body)
    if len(set(names)) != len(names):
        raise ValueError("duplicate stress name")
    return names


def save(path, record):
    with path.open("x", encoding="utf-8") as out:
        json.dump(record, out, indent=2)


def prepare(args, names):
    root = args.root
    if root.is_relative_to(ROOT) or not args.review.strip() or args.threads < 1:
        raise ValueError("provide fresh external scratch, review evidence and positive thread count")
    exe = args.exe.resolve(strict=True)
    commit = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()
    if subprocess.check_output(["git", "status", "--porcelain", "--untracked-files=no"], cwd=ROOT):
        raise ValueError("use a clean reviewed revision")
    root.mkdir()
    save(root / "plan.json", dict(source=commit, registry_sha256=digest(SOURCE), sections=names,
         review=args.review, system=platform.platform(), threads=args.threads, exe=str(exe), sha256=digest(exe)))


def command(folder, plan):
    return [plan["exe"], "--only", folder.name, "--threads", str(plan["threads"]), "--out", str(folder)]


def run(folder, plan):
    exe = Path(plan["exe"])
    if digest(exe) != plan["sha256"] or platform.platform() != plan["system"]:
        raise ValueError("executable or host changed")
    folder.mkdir()
    temp = folder / "temp"
    temp.mkdir()
    env = {k: v for k, v in os.environ.items() if not k.startswith("BLENDITY_")}
    env.update(TEMP=str(temp), TMP=str(temp), TMPDIR=str(temp), OPTIX_CACHE_PATH=str(temp / "optix"))
    for key in ("PREFS_DIR", "CACHE_DIR", "AI_DIR"):
        path = folder / key.lower()
        path.mkdir()
        env["BLENDITY_" + key] = str(path)
    # stress_main sets PROJECT and TRASH itself under the process's temporary directory.
    argv = command(folder, plan)
    with (folder / "run.log").open("xb") as log:
        result = subprocess.run(argv, env=env, cwd=folder, stdout=log, stderr=subprocess.STDOUT)
    save(folder / "exit.json", dict(argv=argv, exit=result.returncode, sha256=digest(exe),
                                    project=str(temp / "blendity_stress/project"), source=plan["source"]))
    if result.returncode or digest(exe) != plan["sha256"]:
        raise ValueError(f"{folder}: stress failed or binary changed")


def inspect(folder, plan):
    receipt = json.loads((folder / "exit.json").read_text(encoding="utf-8"))
    project = folder / "temp/blendity_stress/project"
    if (receipt != dict(argv=command(folder, plan), exit=0, sha256=plan["sha256"],
                        project=str(project), source=plan["source"]) or not project.is_dir()
            or project.resolve() != project):
        raise ValueError("inconsistent or failed run")
    log = (folder / "run.log").read_text(encoding="utf-8", errors="replace")
    marks = re.findall(r"^\[stress\] (\w+) (started|done) at [0-9]+\.[0-9]+ s$", log, re.M)
    names = [name for name, event in marks if event == "started"]
    if (folder.name not in names or len(set(names)) != len(names)
            or any(n not in plan["sections"] or folder.name not in n for n in names)
            or marks != [(name, event) for name in names for event in ("started", "done")]):
        raise ValueError("missing or inconsistent progress markers")
    reports = list(folder.glob("report_*.md"))
    latest = folder / "latest.md"
    text = latest.read_text(encoding="utf-8")
    if (len(reports) != 1 or digest(latest) != digest(reports[0]) or not re.search(r"^Mode: full *$", text, re.M)
            or not re.search(r"\nTotal run time: [0-9]+\.[0-9]+ s\s*\Z", text) or "\n## " not in text):
        raise ValueError("incomplete or quick report")
    csv = reports[0].with_suffix(".csv")
    if not csv.read_text(encoding="utf-8").startswith("section,values...\n"):
        raise ValueError("missing CSV header")
    alerts = [i for i, line in enumerate(text.splitlines(), 1) if ALERT.search(line)]
    alerts += [f"run.log:{i}" for i, line in enumerate(log.splitlines(), 1) if ALERT.search(line)]
    if len(csv.read_text(encoding="utf-8").splitlines()) < 2:
        alerts.append("no CSV rows")
    return dict(executed=names, review_lines=alerts, evidence={p.name: digest(p) for p in
                (latest, csv, folder / "run.log", folder / "exit.json")})


def audit(root, plan, baseline):
    base = perf_suite.read_tables(str(baseline))
    if not base:
        raise ValueError("provide a populated baseline")
    result = dict(plan=plan, baseline=str(baseline), baseline_sha256=digest(baseline),
                  incomplete={}, receipts={}, findings=[], slow_rows=[])
    # Prefer the most specific report when --only also ran other names.
    seen = set()
    for name in sorted(plan["sections"], key=len, reverse=True):
        folder = root / name
        try:
            receipt = inspect(folder, plan)
        except (OSError, ValueError) as exc:
            result["incomplete"][name] = str(exc)
            continue
        result["receipts"][name] = receipt
        tables = perf_suite.read_tables(str(folder / "latest.md"))
        if len(receipt["executed"]) > 1:
            tables = {title: rows for title, rows in tables.items() if title not in seen}
        seen.update(tables)
        for finding in perf_suite.compare(tables, base):
            result["findings"].append([name, *finding])
        for title, rows in tables.items():
            for (head, label, occurrence), (_, row) in perf_suite.keyed_rows(rows).items():
                for column, cell in zip(head[1:], row[1:]):
                    value = perf_suite.numeric(cell)
                    if value is None or not math.isfinite(value) or value < 0 or not perf_suite.time_column(column):
                        continue
                    if re.search(r"\bms\b", column, re.I):
                        ms = value
                    elif re.search(r"\bs\b", column):
                        ms = 1000 * value
                    else:
                        continue
                    result["slow_rows"].append(dict(ms=ms, section=name, table=title, row=label,
                                                    occurrence=occurrence, column=column))
    result["slow_rows"].sort(key=lambda row: -row["ms"])
    return result


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("root", type=Path)
    sub = cli.add_subparsers(dest="action", required=True)
    sub.add_parser("list")
    prep = sub.add_parser("prepare")
    prep.add_argument("exe", type=Path)
    prep.add_argument("--review", required=True, help="review and build log references")
    prep.add_argument("--threads", type=int, default=4)
    sub.add_parser("run").add_argument("sections", nargs="+", help="registered names or all")
    sub.add_parser("audit").add_argument("baseline", type=Path)
    args = cli.parse_args()
    args.root = args.root.resolve()
    names = registry(SOURCE.read_text(encoding="utf-8"))
    if args.action == "list":
        print("\n".join(names))
    elif args.action == "prepare":
        prepare(args, names)
    else:
        plan = json.loads((args.root / "plan.json").read_text(encoding="utf-8"))
        if plan["sections"] != names or plan["registry_sha256"] != digest(SOURCE):
            cli.error("stress registry differs from plan")
        if args.action == "run":
            if subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip() != plan["source"]:
                cli.error("revision differs from reviewed plan")
            selected = names if args.sections == ["all"] else args.sections
            if len(selected) != len(set(selected)) or not set(selected) <= set(names):
                cli.error("invalid section selection")
            for name in selected:
                run(args.root / name, plan)
        else:
            result = audit(args.root, plan, args.baseline)
            print(json.dumps(result, indent=2))
            if result["incomplete"] or any(v["review_lines"] for v in result["receipts"].values()):
                raise SystemExit(2)
            if perf_suite.failing([f[1:] for f in result["findings"]]):
                raise SystemExit(1)
