# SPDX-License-Identifier: GPL-2.0-or-later
"""Inventory, run or audit reviewed full stress sections. Only 'run' starts native programs."""
import argparse
from collections import Counter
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
COUNTERS = {"problems", "new overlaps", "doubles after drawing", "size errors", "bad weights",
            "missed frames", "stale frames", "mismatches", "failures"}
ALERT = re.compile(r"\b(?:skip(?:ped)?|unavailable|unsupported|failed|failure|error|mismatch|"
                   r"[1-9]\d* problems?|problems in all rows: [1-9]\d*|"
                   r"not started|not met|not built|no display|nothing measured|no devices?|no gpu|not available|could not)\b", re.I)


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


def receipt_tables(text):
    # Report::row surrounds each cell with exactly one space. Removing more
    # loses indentation in labels such as Unity's "  make_objects". Keep
    # perf_suite's trimmed table keys separate for baseline comparisons.
    tables = {}
    title = None
    for line in text.splitlines():
        if line.startswith(("## ", "### ")):
            title = line.lstrip("#").strip()
            rows = tables.setdefault(title, [])
        elif title and line.startswith("|---"):
            if not rows:
                raise ValueError(f"missing Markdown header: {title}")
            rows[-1] = perf_suite.HEADER + rows[-1]
        elif title and line.startswith("|"):
            if not (line.startswith("| ") and line.endswith(" |")):
                raise ValueError(f"malformed Markdown row: {title}")
            rows.append(line[2:-2].split(" | "))
    return tables


def check_rows(tables, csv_lines):
    # Report::row writes the title verbatim, then quotes only cells containing
    # commas or quotes. The operations survey also emits CSV-only detail rows.
    def cell(value):
        return '"' + value.replace('"', '""') + '"' if ',' in value or '"' in value else value

    available = Counter(csv_lines)
    alerts = []
    checked = 0
    for title, rows in measurement_tables(tables).items():
        for head, body in perf_suite.split_tables(rows):
            for row in body:
                expected = title + "," + ",".join(map(cell, row))
                if not available[expected]:
                    raise ValueError(f"CSV missing Markdown row: {title} / {row[0]}")
                available[expected] -= 1
                checked += 1
                if len(row) != len(head):
                    alerts.append(f"column count differs: {title} / {row[0]}")
                for column, value in zip(head, row):
                    if column.strip().lower() in COUNTERS and not re.fullmatch(r"0+(?:\.0+)?", value.strip()):
                        alerts.append(f"{title} / {row[0]}: {column} = {value}")
    if not checked:
        alerts.append("no measured Markdown rows")
    return alerts


def inspect(folder, plan):
    receipt = json.loads((folder / "exit.json").read_text(encoding="utf-8"))
    project = folder / "temp/blendity_stress/project"
    if (receipt != dict(argv=command(folder, plan), exit=0, sha256=plan["sha256"],
                        project=str(project), source=plan["source"]) or not project.is_dir()
            or project.resolve() != project):
        raise ValueError("inconsistent or failed run")
    log = (folder / "run.log").read_text(encoding="utf-8", errors="replace")
    latest = folder / "latest.md"
    text = latest.read_text(encoding="utf-8")
    log_lines, report_lines = log.splitlines(), text.splitlines()
    marks = []
    for i, line in enumerate(log_lines):
        prefix, marker, rest = line.partition("[stress]")
        if not marker:
            continue
        match = re.fullmatch(r" (\w+) (started|done) at [0-9]+\.[0-9]+ s", rest)
        if not match:
            raise ValueError("malformed progress markers")
        # stderr can interrupt buffered stdout mid-note. Require both pieces
        # to reproduce Report::note's Markdown text before accepting the marker.
        if prefix.strip(" \t"):
            continuation = log_lines[i + 1] if i + 1 < len(log_lines) else ""
            note = "> " + prefix.removeprefix("  -> ") + continuation
            if match[2] != "done" or not prefix.startswith("  -> ") or not continuation or note not in report_lines:
                raise ValueError("inconsistent progress markers inside console output")
        marks.append(match.groups())
    names = [name for name, event in marks if event == "started"]
    if (folder.name not in names or len(set(names)) != len(names)
            or any(n not in plan["sections"] or folder.name not in n for n in names)
            or marks != [(name, event) for name in names for event in ("started", "done")]):
        raise ValueError("missing or inconsistent progress markers")
    reports = list(folder.glob("report_*.md"))
    if [s.strip() for s in re.findall(r"^Threads: (.*)$", text, re.M)] != [str(plan["threads"])]:
        raise ValueError("reported thread count differs from plan")
    if (len(reports) != 1 or digest(latest) != digest(reports[0]) or not re.search(r"^Mode: full *$", text, re.M)
            or not re.search(r"\nTotal run time: [0-9]+\.[0-9]+ s\s*\Z", text) or "\n## " not in text):
        raise ValueError("incomplete or quick report")
    csv = reports[0].with_suffix(".csv")
    lines = csv.read_text(encoding="utf-8").splitlines()
    if not lines or lines[0] != "section,values...":
        raise ValueError("missing CSV header")
    alerts = [i for i, line in enumerate(report_lines, 1) if ALERT.search(line)]
    alerts += [f"run.log:{i}" for i, line in enumerate(log_lines, 1) if ALERT.search(line)]
    alerts.extend(check_rows(receipt_tables(text), lines[1:]))
    return dict(executed=names, review_lines=alerts, evidence={p.name: digest(p) for p in
                (latest, csv, folder / "run.log", folder / "exit.json")})


def measurement_tables(tables):
    # stress_main appends these measurements to the operator table without
    # a new header. Keep raw cell text intact for exact CSV verification.
    title = "Vertex groups through every Edit Mode operator"
    if title not in tables:
        return tables
    output = []
    for head, body in perf_suite.split_tables(tables[title]):
        output.append(perf_suite.HEADER + head)
        for row in body:
            if not row[0].endswith("(ms)") and row[-2:] != ["-", "-"]:
                output.append(row)
                continue
            if (head != ["mesh", "ops", "size errors", "bad weights", "moved weights"]
                    or row[3:] != ["-", "-"] or not all(re.fullmatch(r"\d+\.\d+", v) for v in row[1:3])):
                raise ValueError(f"ambiguous vertex group timing: {row}")
            if re.fullmatch(r"Weight Paint on \d+ vertices: a dab / a stroke's press and release \(ms\)", row[0]):
                units = ["dab ms", "press and release ms"]
            elif re.fullmatch(r"Subdivision of \d+ vertices: no groups / two groups carried \(ms\)", row[0]):
                units = ["no groups ms", "two groups carried ms"]
            else:
                raise ValueError(f"unknown vertex group timing: {row}")
            output.extend([perf_suite.HEADER + ["operation", *units, "-", "-"], row, perf_suite.HEADER + head])
    return {**tables, title: output}


def duration_scale(column):
    if column.lower() in {"budget ms", "target ms"}:
        return None
    # Require a unit token, never a possessive or a rate denominator.
    units = list(re.finditer(r"(?:^|[\s(\[])(ms|s)\b", column, re.I))
    if len(units) != 1 or re.search(r"(?:/|\bper)\s*\(?\s*$", column[:units[0].start(1)], re.I):
        return None
    return 1 if units[0].group(1).lower() == "ms" else 1000


def comparison_tables(path):
    # The shared comparator also checks frames and memory. Mask only its
    # spurious duration matches so they cannot hide a later true timing.
    result = {}
    for title, rows in measurement_tables(perf_suite.read_tables(str(path))).items():
        output = result[title] = []
        for head, body in perf_suite.split_tables(rows):
            output.append(perf_suite.HEADER + head)
            mask = {i for i, column in enumerate(head) if i and perf_suite.time_column(column)
                    and re.search(r"\b(?:ms|s)\b", column, re.I) and duration_scale(column) is None}
            for row in body:
                if "NOT STARTED" in row:
                    continue  # Still recorded in the receipt's review lines.
                if (head[3:4] == ["CG ms"] and len(row) == 4
                        and re.fullmatch(r"Smart UV torus \(subdiv \d+\)", row[0])):
                    # stress_main appends Smart Project timings to the LSCM grid.
                    output.extend([perf_suite.HEADER + head[:3] + ["Smart UV Project ms"],
                                   row, perf_suite.HEADER + head])
                    continue
                output.append(["" if i in mask and v != "OVER" else v for i, v in enumerate(row)] if mask else row)
    return result


def audit(root, plan, baseline):
    base = comparison_tables(baseline)
    if not base:
        raise ValueError("provide a populated baseline")
    result = dict(plan=plan, baseline=str(baseline), baseline_sha256=digest(baseline),
                  incomplete={}, receipts={}, findings=[], slow_rows=[], unmatched_rows=[])
    # Prefer the most specific report when --only also ran other names.
    seen = set()
    for name in sorted(plan["sections"], key=len, reverse=True):
        folder = root / name
        try:
            receipt = inspect(folder, plan)
            tables = comparison_tables(folder / "latest.md")
        except (OSError, ValueError) as exc:
            result["incomplete"][name] = str(exc)
            continue
        result["receipts"][name] = receipt
        if len(receipt["executed"]) > 1:
            tables = {title: rows for title, rows in tables.items() if title not in seen}
        seen.update(tables)
        for finding in perf_suite.compare(tables, base):
            result["findings"].append([name, *finding])
        for title, rows in tables.items():
            reference = perf_suite.keyed_rows(base.get(title, []))
            for (head, label, occurrence), (_, row) in perf_suite.keyed_rows(rows).items():
                found = reference.get((head, label, occurrence))
                measurable = comparable = False
                for i, (column, cell) in enumerate(zip(head[1:], row[1:]), 1):
                    value = perf_suite.numeric(cell)
                    if value is None or not math.isfinite(value) or value < 0 or not perf_suite.time_column(column):
                        continue
                    measurable = True
                    if found and i < len(found[1]) and (perf_suite.numeric(found[1][i]) or 0) > 0:
                        comparable = True
                    scale = duration_scale(column)
                    if scale is None:
                        continue
                    ms = scale * value
                    result["slow_rows"].append(dict(ms=ms, section=name, table=title, row=label,
                                                    occurrence=occurrence, column=column))
                if measurable and not comparable:
                    result["unmatched_rows"].append(dict(section=name, table=title, row=label,
                                                         occurrence=occurrence, header=head))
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
            if result["incomplete"] or result["unmatched_rows"] or any(v["review_lines"] for v in result["receipts"].values()):
                raise SystemExit(2)
            if perf_suite.failing([f[1:] for f in result["findings"]]):
                raise SystemExit(1)
