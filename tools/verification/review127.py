# SPDX-License-Identifier: GPL-2.0-or-later
"""Read-only 1.2.7 combined review inventory. Never signs off or deploys."""
import argparse
import ast
import csv
import hashlib
import json
from pathlib import Path
import re
import stat
import subprocess
import sys

BASE = "5e67f86246f737d9fb708239167724bc68fdae2d"
BOARD = "docs/testing/ownership127.csv"
ENGINES = ("unity", "unreal", "godot", "blender")
TRIALS = {f"{case}-{engine}": (case, engine) for engine in ENGINES for case in ("room", "qualify")}
TRIALS["connected-unity"] = ("connected", "unity")
INPUTS = ("plan", "runs", "capabilities")
RAW = tuple(f"{kind}-{engine}" for engine in ENGINES for kind in INPUTS)
CONNECTED = ("Q2-receipt", "Q2-capture0", "Q2-capture1")
CHECKS = (*RAW, *CONNECTED, "source", "documentation", "upgrade-recovery", "Q3", "Q4-unity",
          "Q4-unreal", "Q4-godot", "Q4-blender", "independent-review", *TRIALS)
EXCLUDES = tuple(":(exclude,icase)" + name for name in
                 ("Assets", "Renders", "Screenshots", "research"))


def git(root, *args):
    return subprocess.check_output(["git", *args], cwd=root)


def files(root):
    names = git(root, "ls-files", "-z", "--cached", "--others", "--exclude-standard",
                "--", ".", *EXCLUDES)
    return set(names.decode().split("\0")) - {""}


def snapshot(root, names):
    digest = hashlib.sha256()
    checked = {root}
    for name in sorted(names):
        path = root / name
        if not path.is_relative_to(root) or ".." in path.parts:
            raise ValueError(f"outside checkout: {name}")
        entry = path
        while entry not in checked:
            info = entry.lstat()
            if stat.S_ISLNK(info.st_mode) or getattr(info, "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT:
                raise ValueError(f"linked checkout entry: {entry}")
            checked.add(entry)
            entry = entry.parent
        digest.update(name.encode() + b"\0")
        digest.update(hashlib.sha256(path.read_bytes()).digest())
    return digest.hexdigest()


def documentation(root, names):
    with (root / BOARD).open(encoding="utf-8-sig", newline="") as stream:
        rows = list(csv.DictReader(stream))
    expected = [f"{prefix}{i}" for prefix in "CHLRIABGUQ" for i in range(1, 9)]
    if [row["id"] for row in rows] != expected:
        return ["C8 ownership board incomplete or reordered"]
    gaps = []
    for number, row in enumerate(rows, 1459):
        if number > 1535:
            break
        for field, folder in (("spec", "docs/tasks"), ("fragment", "changelog.d")):
            name = row[field]
            if name not in names or not name.startswith(f"{folder}/{number}-"):
                gaps.append(f"{row['id']} missing {name}")
                continue
            body = (root / name).read_text(encoding="utf-8-sig")
            if not body.strip() or (field == "spec" and not re.search(
                    r"(?im)^- \*\*Status:\*\* (in review|done)\s*$", body)):
                gaps.append(f"{row['id']} incomplete {name}")
    return gaps


def launcher_groups(path):
    # Read the literal argv passed to subprocess.run without executing the checkout.
    tree = ast.parse(path.read_text(encoding="utf-8-sig"), filename=str(path))
    for call in ast.walk(tree):
        if not isinstance(call, ast.Call) or not call.args or not isinstance(call.func, ast.Attribute):
            continue
        if call.func.attr != "run" or not isinstance(call.args[0], (ast.List, ast.Tuple)):
            continue
        argv = call.args[0].elts
        for flag, value in zip(argv, argv[1:]):
            if isinstance(flag, ast.Constant) and flag.value == "--group" and isinstance(value, ast.Constant):
                yield value.value


def launcher_gaps(root, table):
    entries = re.split(r'\{\s*"([^"]+)"\s*,', table)[1:]
    groups = dict(zip(entries[::2], entries[1::2]))
    gaps = []
    for name, symbol in (("connected_room127", "tests_connected_room127"),
                         ("artist_flow127", "run_artist_flow127_tests")):
        launcher = root / "tools/verification" / (name + ".py")
        group = "p127_" + name
        if not launcher.is_file() or list(launcher_groups(launcher)) != [group]:
            gaps.append(f"{launcher.name} must select --group {group}")
        if not re.search(rf"[;{{}}]\s*{symbol}\s*\(\s*\)\s*;", groups.get(group, "")):
            gaps.append(f"{group} must call {symbol}")
    return gaps


def registration(root, added, *, check_launchers=False):
    runner = (root / "tests/test_main.cpp").read_text(encoding="utf-8")
    table = runner.split("static const TestGroup kTestGroups[] = {")[-1].split("\n};")[0]
    table = re.sub(r"//[^\n]*|/\*.*?\*/", "", table, flags=re.S)
    gaps = launcher_gaps(root, table) if check_launchers else []
    for name in sorted(added):
        if not re.fullmatch(r"tests/test_[^/]+\.cpp", name):
            continue
        body = (root / name).read_text(encoding="utf-8-sig")
        # File-local helpers belong to their public test group, not kTestGroups.
        body = re.sub(r"^namespace\s*\{.*?^\}\s*//\s*namespace\b", "", body, flags=re.M | re.S)
        for symbol in re.findall(r"^void (\w+)\(\)\s*\{", body, re.M):
            if not re.search(rf"(?:^|[;{{}}])\s*{symbol}\s*\(\s*\)\s*;", table, re.M):
                gaps.append(f"inspect registration: {name} {symbol}")
    return gaps


def label(value):
    return isinstance(value, str) and bool(value.strip())


def unique(pairs):
    result = dict(pairs)
    if len(result) != len(pairs):
        raise ValueError("duplicate JSON field")
    return result


def comparison(report, engine, inputs):
    from native127 import FEATURES, compare

    runtime = report["runtime"]
    if not label(runtime["version"]) or not label(runtime["path"]):
        return False
    plan, runs, observed = (inputs[f"{kind}-{engine}"] for kind in INPUTS)
    if set(observed) != set(FEATURES):
        return False
    replay = compare(engine, runtime, plan, runs, observed)
    # JSON comparison distinguishes boolean substitutions from numeric measurements.
    return (not replay["violations"] and
            json.dumps(report, sort_keys=True, allow_nan=False) ==
            json.dumps(replay, sort_keys=True, allow_nan=False))


def connected(trial, inputs, paths, digests):
    import connected_room127 as q2
    import room127

    step, = trial["steps"]
    root = paths["connected-unity"].parent / "connected"
    if (len(step) != 7 or Path(step[2]).name != "connected_room127.py"
            or Path(step[3]) != root or Path(step[6]) != Path(trial["runtime"]["path"])):
        return False
    for key in CONNECTED:
        if paths[key] != root / (key[3:] + ".json"):
            return False
    receipt = inputs["Q2-receipt"]
    token, pid = receipt["run"], receipt["pid"]
    if (not re.fullmatch("[a-f0-9]{32}", token) or type(pid) is not int or pid <= 0
            or receipt["captures"] != [digests[key] for key in CONNECTED[1:]]
            or receipt["probe"] != q2.digest(q2.PROBE)
            or receipt["bridge"] != q2.hashes(q2.smoke.BRIDGE)):
        return False
    binaries = receipt["binaries"]
    if not isinstance(binaries, list) or len(binaries) != 3:
        return False
    first, second = (receipt["inputs"][target] for target in q2.TARGETS)
    # Recheck staged data without following any receipt-supplied path.
    for name in ("room.scene", "Blendity.settings"):
        for target, pins in zip(q2.TARGETS, (first, second)):
            path = root / target / name
            if path.resolve() != path or q2.digest(path) != pins[name]:
                return False
        if first[name] == second[name]:
            return False
    if not all(re.fullmatch("[a-f0-9]{64}", value)
               for value in (*binaries, *first.values(), *second.values())):
        return False
    reports = [inputs[key] for key in CONNECTED[1:]]
    q2.validate(json.loads(room127.fixture()["room.json"]), reports, token, pid)
    return True


def native_evidence(key, data, inputs, paths, digests, runtimes):
    payload = json.loads(data, object_pairs_hook=unique)
    if key in RAW or key in CONNECTED:
        inputs[key] = payload
        return True
    if key.startswith("Q4-"):
        engine = key[3:]
        if not comparison(payload, engine, inputs):
            return False
        runtimes[engine] = payload["runtime"]
        return True
    case, engine = TRIALS[key]
    if (payload["engine"] != engine or payload["case"] != case or not payload["steps"]
            or payload["status"] != "commands completed" or payload["runtime"] != runtimes[engine]):
        return False
    return case != "connected" or connected(payload, inputs, paths, digests)

def evidence(record, folder, candidate):
    gaps = []
    authors, reviewer = record["authors"], record["reviewer"]
    if (not isinstance(authors, list) or not authors or not all(map(label, authors))
            or not label(reviewer) or reviewer.strip().casefold() in
            {author.strip().casefold() for author in authors}):
        gaps.append("independent reviewer missing or also a contributor")
    if record.get("verdict") != "approve":
        gaps.append("independent approval outstanding")
    checks = record["checks"]
    if not isinstance(checks, dict) or not isinstance(record["findings"], list):
        raise ValueError("expected checks object and findings array")
    for finding in record["findings"]:
        runs = finding["reruns"]
        if (not label(finding["issue"]) or not label(finding["resolution"])
                or not isinstance(runs, list) or not runs or not all(map(label, runs))
                or not set(runs) <= checks.keys()):
            gaps.append(f"unresolved finding: {finding['issue']}")
    used = set()
    runtimes, inputs, paths, digests = {}, {}, {}, {}
    for key in (*CHECKS, *sorted(checks.keys() - set(CHECKS))):
        check = checks.get(key)
        if not isinstance(check, dict) or check.get("status") != "passed":
            gaps.append(f"{key} missing or unverified")
            continue
        path = (folder / check["log"]).resolve()
        if not path.is_relative_to(folder) or not path.is_file():
            gaps.append(f"{key} missing local log")
            continue
        if path in used:
            gaps.append(f"{key} reused log")
        used.add(path)
        data = path.read_bytes()
        if (check.get("candidate") != candidate or not data.strip()
                or hashlib.sha256(data).hexdigest() != check.get("sha256")):
            gaps.append(f"{key} stale candidate or log")
        elif key == "Q3":
            from artist_flow127 import verify
            verify(data.decode("utf-8-sig").replace("\r\n", "\n"))
        elif key in CHECKS and (key in TRIALS or key in RAW or key in CONNECTED or key.startswith("Q4-")):
            paths[key], digests[key] = path, check["sha256"]
            try:
                if not native_evidence(key, data, inputs, paths, digests, runtimes):
                    gaps.append(f"{key} incomplete or inconsistent evidence")
            except (OSError, KeyError, ValueError, TypeError, IndexError, AttributeError, OverflowError) as error:
                gaps.append(f"{key} invalid evidence: {error}")
    return gaps


def matches_pin(root, names, pin):
    # Hub can create a tree with a temporary index. Include currently untracked files.
    records = git(root, "ls-tree", "-rz", pin).decode().split("\0")
    blobs = {}
    for row in filter(None, records):
        header, name = row.split("\t", 1)
        if name.split("/")[0].lower() in {"assets", "renders", "screenshots", "research"}:
            continue
        mode, kind, oid = header.split()
        if kind != "blob" or mode == "120000" or "\n" in name:
            return False
        blobs[name] = oid
    if blobs.keys() != names:
        return False
    # Apply Git clean filters, including .gitattributes line endings.
    paths = "".join(name + "\n" for name in blobs)
    actual = subprocess.check_output(["git", "hash-object", "--stdin-paths"],
                                     cwd=root, input=paths.encode())
    return actual.decode().splitlines() == list(blobs.values())


def audit(root, pin=None, review=None):
    if git(root, "rev-parse", "--show-prefix").strip():
        raise ValueError("use the repository root")
    names = files(root)
    candidate = snapshot(root, names)
    gaps = documentation(root, names)
    baseline = git(root, "ls-tree", "-rz", "--name-only", BASE, "--", "tests")
    gaps.extend(registration(root, names - set(baseline.decode().split("\0")), check_launchers=True))
    if (root / "VERSION").read_text().strip() != "1.2.7":
        gaps.append("VERSION must be 1.2.7")
    if not pin:
        gaps.append("no Q6 source pin")
    elif not re.fullmatch("[0-9a-f]{40}", pin):
        raise ValueError("expected full Git commit or tree")
    elif not matches_pin(root, names, pin):
        gaps.append("checkout differs from Q6 pin")
    if review:
        record = json.loads(review.read_text(encoding="utf-8-sig"), object_pairs_hook=unique)
        gaps.extend(evidence(record, review.resolve().parent, candidate))
    else:
        gaps.append("no independent review evidence")
    return dict(candidate=candidate, pin=pin, required=CHECKS, gaps=gaps)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("review", nargs="?", type=Path)
    parser.add_argument("--pin")
    args = parser.parse_args()
    try:
        result = audit(args.root.resolve(), args.pin, args.review)
    except (OSError, ValueError, KeyError, TypeError, AttributeError, SyntaxError, ImportError, subprocess.CalledProcessError) as exc:
        sys.exit(f"incomplete review: {exc}")
    print(json.dumps(result, indent=2))
    sys.exit(bool(result["gaps"]))
