#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare joined Live Link providers with the independent 1.2.5 dispatch inventory."""
import argparse
from collections import Counter
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[3]
EXPECTED = Path(__file__).with_name("expected.txt")


def inventory_errors(root, expected, partial=False):
    counts = Counter(expected)
    actual = {path.relative_to(root).as_posix()
              for pattern in ("src/*/ll125/**/*", "tests/ll125/**/*", "stress/ll125/**/*")
              for path in root.glob(pattern)
              if path.is_file() and path.suffix.lower() in (".cpp", ".cc", ".cxx", ".c", ".mm")}
    for name, count in counts.items():
        if count != 1:
            yield f"duplicate inventory entry {name}"
        if not partial and name not in actual:
            yield f"missing {name}"
    for name in sorted(actual - counts.keys()):
        yield f"unregistered {name}"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--partial", action="store_true", help="allow providers still to arrive")
    parser.add_argument("--binary", help="also compare the built runner with sanitizer shards")
    args = parser.parse_args()
    errors = list(inventory_errors(ROOT, EXPECTED.read_text(encoding="utf-8").splitlines(), args.partial))
    for error in errors:
        print(error, file=sys.stderr)
    cmd = [sys.executable, str(ROOT / "tools/dev/test_shards.py"), "--check"]
    source = subprocess.run(cmd).returncode
    binary = subprocess.run(cmd + ["--binary", args.binary]).returncode if args.binary else 0
    return int(bool(errors or source or binary))


if __name__ == "__main__":
    sys.exit(main())
