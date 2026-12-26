#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Verify the Blendity 1.2.5 source pins or inventory five scratch artifacts."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[3]
REVISION = "727fe12adfed8370659e21271e9b94654251219c"
VERSION = "1.2.5"
BRIDGES = {
    "unity": "57fcf69492957b78536fc5f1275259f3bfb01ff3",
    "unreal": "275e44cbe35da3f4250a5fde2a1793332c5aeffa",
    "godot": "637019732295f3f54cd93ac383c32290990b37b7",
    "blender": "a97829333a3e428a6e9092b5ce462cc0db3ad7c3",
}
ARTIFACTS = ("executable", *BRIDGES)


class BaselineError(Exception):
    """A failure safe to show in a shared report."""


class ArgumentParser(argparse.ArgumentParser):
    def error(self, message):
        # argparse's normal diagnostics can echo a supplied path.
        super().error("invalid arguments; see --help")


def git(repo, subject, *args):
    # Explicitly select a worktree's .git entry or a bare repository.
    # Git's implicit discovery could otherwise walk up to a different checkout.
    git_dir = repo / ".git"
    env = {key: value for key, value in os.environ.items() if not key.startswith("GIT_")}
    env["GIT_NO_LAZY_FETCH"] = "1"
    try:
        if not git_dir.exists():
            git_dir = repo
        return subprocess.check_output(
            ["git", "--no-replace-objects", "--git-dir", str(git_dir), *args],
            stderr=subprocess.DEVNULL,
            env=env,
        )
    except (OSError, subprocess.CalledProcessError):
        raise BaselineError(f"{subject}: local Git object unavailable") from None


def verify_source(repo):
    """Verify the designated commit independently of the checked-out candidate."""
    if git(repo, "source", "cat-file", "-t", REVISION).strip() != b"commit":
        raise BaselineError("source: expected a Git commit")
    expected_version = (VERSION + "\n").encode("ascii")
    if git(repo, "version", "cat-file", "blob", f"{REVISION}:VERSION") != expected_version:
        raise BaselineError("version: baseline pin mismatch")
    for name, tree in BRIDGES.items():
        ref = f"{REVISION}:bridges/{name}"
        actual = git(repo, name, "rev-parse", "--verify", ref).strip()
        if actual != tree.encode("ascii") or git(repo, name, "cat-file", "-t", ref).strip() != b"tree":
            raise BaselineError(f"{name}: baseline tree pin mismatch")
    return {"commit": REVISION, "version": VERSION, "bridge_trees": dict(BRIDGES)}


def digest_file(path, role):
    digest = hashlib.sha256()
    size = 0
    try:
        if not path.is_file():
            raise BaselineError(f"{role}: expected a regular file")
        with path.open("rb") as stream:
            for block in iter(lambda: stream.read(1024 * 1024), b""):
                size += len(block)
                digest.update(block)
    except (OSError, ValueError):
        raise BaselineError(f"{role}: artifact unreadable") from None
    if not size:
        raise BaselineError(f"{role}: artifact is empty")
    return digest.hexdigest()


def unique_fields(pairs):
    fields = {}
    for key, value in pairs:
        if key in fields:
            raise BaselineError("inventory: duplicate expected manifest field")
        fields[key] = value
    return fields


def inventory_artifacts(paths, expected=None):
    """Inventory the exact five supplied file streams by public role label."""
    if paths.keys() != set(ARTIFACTS):
        raise BaselineError("inventory: expected the executable and all four bridge packages")
    result = {"sha256": {role: digest_file(paths[role], role) for role in ARTIFACTS}}
    if expected is None:
        return result
    try:
        manifest = json.loads(expected.read_bytes(), object_pairs_hook=unique_fields)
    except (OSError, ValueError, RecursionError):
        raise BaselineError("inventory: expected manifest unreadable") from None
    if manifest != result:
        raise BaselineError("inventory: expected manifest or artifact digest mismatch")
    return result


def main(argv=None):
    parser = ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    source = commands.add_parser("source", help="check the immutable Git commit and bridge trees")
    source.add_argument("--repo", type=Path, default=ROOT)
    inventory = commands.add_parser("inventory", help="hash explicitly supplied scratch artifacts")
    for role in ARTIFACTS:
        inventory.add_argument(f"--{role}", metavar="FILE", type=Path, required=True)
    inventory.add_argument("--expect", metavar="JSON", type=Path, help="compare with a prior inventory")
    args = parser.parse_args(argv)
    try:
        if args.command == "source":
            result = verify_source(args.repo)
        else:
            paths = {role: getattr(args, role) for role in ARTIFACTS}
            result = inventory_artifacts(paths, args.expect)
    except BaselineError as exc:
        print(f"Baseline check failed: {exc}", file=sys.stderr)
        return 1
    print(json.dumps(result, indent=2, sort_keys=True))
    return 0


if __name__ == "__main__":
    sys.exit(main())
