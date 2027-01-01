# SPDX-License-Identifier: GPL-2.0-or-later
"""Hub-only Windows folder update. Q6 supplies verified hashes, Q8 checks the result.

Call deploy with reviewed inventories and prior package ownership. Keep the returned
recovery directory until final-path checks pass. Call rollback on failed acceptance.
Only one Hub operation may run at a time. No default installation path or launches.
"""
import hashlib
import json
import os
from pathlib import Path
import shutil
import stat
import subprocess
import tempfile
import time


def _check(path):
    info = path.lstat()
    if stat.S_ISLNK(info.st_mode) or getattr(info, "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT:
        raise ValueError(f"Linked path: {path}")
    # Copying one name of a hard-linked file would silently split its identity.
    if stat.S_ISREG(info.st_mode) and info.st_nlink > 1:
        raise ValueError(f"Hard-linked file: {path}")
    return info


def _directory(path):
    path = Path(path).absolute()
    if ".." in path.parts or path == path.parent:
        raise ValueError(f"Expected a distribution folder: {path}")
    for parent in (*path.parents, path):
        if not stat.S_ISDIR(_check(parent).st_mode):
            raise ValueError(f"Expected directory: {parent}")
    return path.resolve(strict=True)


def inventory(root):
    """Hash regular files without following junctions or skipping unreadable trees."""
    root = _directory(root)
    todo = [root]
    result = {}
    while todo:
        path = todo.pop()
        mode = _check(path).st_mode
        if stat.S_ISDIR(mode):
            todo.extend(path.iterdir())
            continue
        if not stat.S_ISREG(mode):
            raise ValueError(f"Unexpected file type: {path}")
        digest = hashlib.sha256()
        with path.open("rb") as stream:
            for chunk in iter(lambda: stream.read(1024 * 1024), b""):
                digest.update(chunk)
        result[path.relative_to(root).as_posix()] = digest.hexdigest()
    return result


def verify(target, expected):
    actual = inventory(target)
    if actual != expected:
        changed = sorted(k for k in actual.keys() | expected.keys() if actual.get(k) != expected.get(k))
        raise ValueError(f"Inventory mismatch in {target}: {changed[:8]}")


def _editor_running(target):
    if os.name != "nt":
        raise OSError("Windows process check required")
    # An inaccessible process path cannot establish that this editor is elsewhere.
    command = """
    $ErrorActionPreference = 'Stop'
    foreach ($p in Get-Process) {
        if ($p.ProcessName -notin 'Blendity','Blendity-full','Blendity-lite') { continue }
        if (!$p.Path -or ([IO.Path]::GetDirectoryName($p.Path) -eq $env:BLENDITY_UPDATE_ROOT)) {
            exit 10
        }
    }
    exit 0
    """
    shell = Path(os.environ["SystemRoot"]) / "System32/WindowsPowerShell/v1.0/powershell.exe"
    result = subprocess.run([shell, "-NoProfile", "-NonInteractive", "-Command", command],
                            env=dict(os.environ, BLENDITY_UPDATE_ROOT=str(target)),
                            creationflags=subprocess.CREATE_NO_WINDOW, timeout=30)
    if result.returncode == 10:
        return True
    result.check_returncode()
    return False


def _wait(target, timeout):
    deadline = time.monotonic() + timeout
    while _editor_running(target):
        remaining = deadline - time.monotonic()
        if remaining <= 0:
            raise TimeoutError(f"Waiting for editor exit: {target}")
        time.sleep(min(1, remaining))


def _swap(target, incoming, saved, expected, original=None):
    """Both renames stay on the same volume. Restore on rename or hash failure."""
    target.rename(saved)
    try:
        incoming.rename(target)
        try:
            if original is not None:
                verify(saved, original)
            verify(target, expected)
        except BaseException:
            target.rename(incoming)
            raise
    except BaseException:
        saved.rename(target)
        raise


def deploy(target, payload, expected_current, expected_payload, managed, *, timeout=300):
    target, payload = _directory(target), _directory(payload)
    if target.is_relative_to(payload) or payload.is_relative_to(target):
        raise ValueError("Separate the payload and destination trees")
    before, package = dict(expected_current), dict(expected_payload)
    verify(target, before)
    verify(payload, package)
    if not before or not {"Blendity.exe", "Blendity-full.exe"} <= package.keys():
        raise ValueError("Require existing distribution and verified Lite and Full payload")
    owned = set(managed)
    if not owned <= before.keys():
        raise ValueError("Unknown prior package files")
    preserved = {name: digest for name, digest in before.items() if name not in owned}
    if set(map(str.casefold, preserved)) & set(map(str.casefold, package)):
        raise ValueError("Payload would replace an unowned file")
    after = preserved | package

    recovery = Path(tempfile.mkdtemp(prefix=".deploy127-", dir=target.parent))
    stage = recovery / "stage"

    def skip_owned(folder, names):
        return [name for name in names if (Path(folder) / name).relative_to(target).as_posix() in owned]

    # Keep empty custom directories too. The original tree itself becomes the backup.
    try:
        shutil.copytree(target, stage, ignore=skip_owned)
        shutil.copytree(payload, stage, dirs_exist_ok=True)
        verify(stage, after)
        receipt = dict(target=str(target), before=before, after=after, preserved=preserved,
                       installed_id=stage.stat().st_ino)
        (recovery / "receipt.json").write_text(json.dumps(receipt, indent=2), encoding="utf-8")
        _wait(target, timeout)
        verify(target, before)
        if _editor_running(target):
            raise RuntimeError("Editor restarted during verification")
    except BaseException:
        # No original files enter this unique scratch directory until _swap.
        shutil.rmtree(recovery)
        raise
    _swap(target, stage, recovery / "previous", after, before)
    return recovery


def rollback(target, recovery, *, timeout=300):
    """Retain even a corrupted candidate for diagnosis and preserve any late writes."""
    target, recovery = _directory(target), _directory(recovery)
    if recovery.parent != target.parent or not recovery.name.startswith(".deploy127-"):
        raise ValueError("Expected sibling recovery directory")
    record = recovery / "receipt.json"
    _check(record)
    receipt = json.loads(record.read_text(encoding="utf-8"))
    if receipt["target"] != str(target) or receipt["installed_id"] != target.stat().st_ino:
        raise ValueError("Recovery does not belong to this deployment")
    previous, failed = recovery / "previous", recovery / "failed"
    verify(previous, receipt["before"])
    _wait(target, timeout)
    _swap(target, previous, failed, receipt["before"])
    return failed
