# SPDX-License-Identifier: GPL-2.0-or-later
"""Structural checks for completed, trusted local Mansion transactions."""
import json
import re
import stat
from pathlib import Path

PHASES = ("prepare", "ready", "capture", "sender", "receiver", "complete", "ack")


def _require(ok, reason):
    if not ok:
        raise ValueError(reason)


def _unique(pairs):
    record = dict(pairs)
    _require(len(record) == len(pairs), "duplicate capture key")
    return record


def _integer(raw):
    _require(not raw.startswith("-") and len(raw) <= 19, "invalid unsigned capture value")
    value = int(raw)
    _require(value < 2**63, "capture integer overflow")
    return value


def _read(path):
    _require(stat.S_ISREG(path.lstat().st_mode), f"expected regular file {path}")
    with path.open("rb") as f:
        raw = f.read(16385)
    _require(len(raw) <= 16384, f"oversized {path}")
    r = json.loads(raw.decode("utf-8"), object_pairs_hook=_unique, parse_int=_integer)
    _require(type(r) is dict and all(type(v) in (str, int, type(None)) for v in r.values()),
             f"invalid capture record {path}")
    return r


def _folder(folder):
    _require(stat.S_ISDIR(folder.lstat().st_mode), f"expected directory {folder}")
    for marker in ("sender.abort", "receiver.abort", "pilot.abort"):
        try:
            (folder / marker).lstat()
        except FileNotFoundError:
            continue
        raise ValueError(f"aborted capture {folder / marker}")


def _field(r, name, pattern=r"[!-~]{1,128}"):
    value = r.get(name)
    _require(type(value) is str and re.fullmatch(pattern, value), f"invalid {name}")
    return value


def _binding(r, folder):
    tick = r.get("tick")
    _require(tick in (0, 66) and folder.name == str(tick), "wrong capture tick")
    sequence = r.get("sequence")
    _require(type(sequence) is int and sequence > 0, "invalid applied sequence")
    return dict(version=1, capture_id=_field(r, "capture_id", "[0-9a-f]{32}"),
                scene="mansion", revision=_field(r, "revision"), session=_field(r, "session"),
                camera=_field(r, "camera"), sequence=sequence, tick=tick, rate_num=60,
                rate_den=1, time_us=tick * 1_000_000 // 60, eye="Mono", policy="center1-ev0-v1")


def _observations(r, binding, sender):
    state = _field(r, "state_before")
    return dict(state_before=state, state_after=state,
                linear_sha256=_field(r, "linear_sha256", "[0-9a-f]{64}"),
                display_sha256=_field(r, "display_sha256", "[0-9a-f]{64}"),
                evaluated_tick=binding["tick"], shader_time_us=binding["time_us"],
                samples=1, algorithm="path-center" if sender else "urp-center",
                seed=1 if sender else None, exposure_ev=0, view="Standard-sRGB")


def validate_shot(folder):
    """Read one tick directory. Does not verify image content or runtime order."""
    folder = Path(folder)
    try:
        _folder(folder)
        shot = {phase: _read(folder / f"{phase}.json") for phase in PHASES}
    except (OSError, RecursionError) as error:
        raise ValueError(f"unreadable capture {folder}") from error
    binding = _binding(shot["prepare"], folder)
    for phase, r in shot.items():
        expected = binding.copy()
        if phase in ("sender", "receiver"):
            expected.update(_observations(r, binding, phase == "sender"))
        _require(r == expected, f"inconsistent {folder.name}/{phase}")
    return shot


def validate_run(root):
    """Return (shot0, shot66) or raise ValueError. No Look or parity verdict."""
    root = Path(root)
    try:
        _folder(root)
    except OSError as error:
        raise ValueError(f"unreadable run {root}") from error
    first, second = validate_shot(root / "0"), validate_shot(root / "66")
    a, b = first["prepare"], second["prepare"]
    _require(a["session"] == b["session"] and a["camera"] == b["camera"] and
             a["sequence"] < b["sequence"] and a["capture_id"] != b["capture_id"] and
             a["revision"] != b["revision"], "inconsistent capture run")
    return first, second
