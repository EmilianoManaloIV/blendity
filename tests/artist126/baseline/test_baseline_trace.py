# SPDX-License-Identifier: GPL-2.0-or-later
"""Check trace behavior with scripted observations and a real process boundary."""

import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
METRICS = ROOT / "tools/artist126/metrics"
sys.path.insert(0, str(METRICS))
import a126_baseline_trace as trace


def event(stage="input", ns=0, **changes):
    fields = dict(run=1, epoch=1, destination="unity", object=42, edit=1,
                  revision=8, kind="mesh", stage=stage, ns=ns, bytes=0)
    return trace.stamp(**{**fields, **changes})


def exact(*, start=100, count=24, **fields):
    return [
        event("input", start, **fields),
        event("transfer", start + 10, bytes=count, **fields),
        event("applied", start + 20, **fields),
        event("rendered", start + 30, **fields),
    ]


def preview(*, kind="complex", final_revision=9, destination="unity"):
    fields = dict(kind=kind, destination=destination)
    rows = [
        event("input", 100, **fields),
        event("preview_transfer", 110, bytes=12, **fields),
        event("preview_applied", 120, **fields),
        event("preview_rendered", 140, **fields),
        event("transfer", 135, revision=final_revision, bytes=24, **fields),
        event("applied", 160, revision=final_revision, **fields),
        event("rendered", 180, revision=final_revision, **fields),
    ]
    if kind == "complex":
        rows.append(event("release", 130, revision=final_revision, **fields))
    return rows


class TraceRows(unittest.TestCase):
    def test_all_destination_and_edit_labels_yield_separate_rows(self):
        destinations = ("unity", "unreal", "godot", "blender")
        kinds = ("transform", "mesh", "material", "delete", "complex", "texture")
        rows = []
        for index, kind in enumerate(kinds, start=1):
            for destination in destinations:
                key = dict(destination=destination, edit=index, revision=index, kind=kind)
                start = index * 100
                rows.extend(exact(start=start, **key))
                if kind == "complex":
                    rows.append(event("release", start + 7, **key))
        result = trace.summarize(reversed(rows))
        self.assertEqual(len(result), 24)
        self.assertEqual({(row["destination"], row["kind"]) for row in result},
                         {(destination, kind) for destination in destinations for kind in kinds})
        for row in result:
            self.assertEqual(row["first_ns"], 30)
            self.assertEqual(row["final_ns"], 30)
            self.assertEqual(row["bytes"], 24)
            self.assertIsNone(row["preview_ns"])
            self.assertEqual(row["after_release_ns"], 23 if row["kind"] == "complex" else None)

    def test_preview_and_exact_are_reported_separately(self):
        for destination in ("unity", "unreal", "godot", "blender"):
            for kind, after_release in (("complex", 50), ("texture", None)):
                for revision in (8, 9):
                    with self.subTest(destination=destination, kind=kind, revision=revision):
                        rows = preview(kind=kind, final_revision=revision, destination=destination)
                        # 024 queues both texture payloads at the same revision.
                        if kind == "texture" and revision == 9:
                            with self.assertRaisesRegex(ValueError, "invalid final revision"):
                                trace.summarize(reversed(rows))
                            continue
                        [result] = trace.summarize(reversed(rows))
                        self.assertEqual(result, dict(
                            run=1, destination=destination, epoch=1, object=42, edit=1,
                            revision=revision, kind=kind, bytes=36, first_ns=40,
                            final_ns=80, after_release_ns=after_release, preview_ns=40,
                        ))

    def test_independent_trials_destinations_and_aliases_keep_separate_histories(self):
        variants = (
            dict(run=1, destination="unity", object=42, revision=9),
            dict(run=2, destination="unity", object=42, revision=1),
            dict(run=1, destination="unreal", object=42, revision=1),
            dict(run=1, destination="unity", object=43, revision=1),
        )
        # The smaller revisions complete later. Each differs from the first
        # edit in exactly one part of the revision history identity.
        events = [row for index, fields in enumerate(variants)
                  for row in exact(start=index * 100, **fields)]
        observed = trace.summarize(reversed(events))
        self.assertCountEqual(
            [{key: row[key] for key in ("run", "destination", "object", "revision")}
             for row in observed],
            variants,
        )

    def test_reconnect_separates_edits_and_rejects_stale_revisions(self):
        before = exact(epoch=1, revision=8)
        after = exact(epoch=2, start=200, revision=9)
        joined = trace.summarize(after + before)
        self.assertEqual([(row["epoch"], row["revision"]) for row in joined], [(1, 8), (2, 9)])
        for revision in (7, 8):
            with self.subTest(revision=revision), self.assertRaisesRegex(ValueError, "stale"):
                trace.summarize(before + exact(epoch=2, start=200, revision=revision))
        with self.assertRaisesRegex(ValueError, "epoch"):
            trace.summarize(after + exact(epoch=1, start=300, object=77, revision=10))

    def test_late_frame_from_old_epoch_or_revision_is_rejected(self):
        old = exact(start=0, edit=1, revision=8)
        # Older edit applied at 20, newer edit applied at 25, older frame at 30.
        after = exact(start=5, edit=2, revision=9)
        with self.assertRaisesRegex(ValueError, "stale rendered revision"):
            trace.summarize(old + after)
        reconnected = [{**row, "epoch": 2, "object": 43} for row in after]
        with self.assertRaisesRegex(ValueError, "stale receiver epoch"):
            trace.summarize(old + reconnected)

    def test_late_frame_is_rejected_once_input_uses_a_new_connection(self):
        before = exact(start=0, epoch=1, revision=8)
        reconnected = exact(start=25, epoch=2, revision=9)
        # The new connection takes input at 25. The old connection reports
        # a frame at 30, before any receiver-side event for the new connection.
        with self.assertRaises(ValueError):
            trace.summarize(before + reconnected)

    def test_newer_preview_application_invalidates_an_older_exact_frame(self):
        before = exact(start=100, edit=1, revision=7)
        newer = [{**row, "edit": 2, "ns": row["ns"] + 1}
                 for row in preview(kind="texture")]
        # Exact apply is at 120, newer preview apply at 121, and the old
        # exact frame at 130. Both traces are individually complete.
        with self.assertRaises(ValueError):
            trace.summarize(before + newer)

    def test_newer_preview_application_invalidates_an_older_preview_frame(self):
        before = preview(kind="texture")
        later_stamps = {
            "input": 111, "preview_transfer": 115, "preview_applied": 130,
            "preview_rendered": 150, "transfer": 175, "applied": 185,
            "rendered": 190,
        }
        newer = [
            {**row, "edit": 2, "revision": row["revision"] + 1,
             "ns": later_stamps[row["stage"]]}
            for row in preview(kind="texture")
        ]
        # The older preview frame is observed at 140, after the newer
        # preview is applied at 130. All exact revision events advance.
        with self.assertRaises(ValueError):
            trace.summarize(before + newer)

    def test_preview_must_exceed_prior_commit(self):
        stale = exact(start=0, epoch=1, edit=1, revision=8)
        newer_final = [{**row, "epoch": 2} for row in preview()]
        with self.assertRaisesRegex(ValueError, "stale"):
            trace.summarize(stale + newer_final)

    def test_apply_order_uses_stamps_and_has_a_deterministic_tie_breaker(self):
        # The edit with the larger number commits first.
        before = exact(start=0, edit=2, revision=8)
        after = exact(start=11, edit=1, revision=9)
        self.assertEqual([row["revision"] for row in trace.summarize(after + before)], [9, 8])
        edits = exact(start=0, edit=1, revision=8) + exact(start=0, edit=2, revision=9)
        tied = [{**row, "ns": 0} for row in edits]
        self.assertEqual(trace.summarize(tied), trace.summarize(reversed(tied)))

    def test_incomplete_canceled_and_mixed_epoch_sequences_are_rejected(self):
        rows = preview()
        cases = {
            "empty": [],
            "final frame missing": exact()[:-1],
            "canceled after preview": rows[:4],
            "release missing": rows[:-1],
            "preview apply missing": rows[:2] + rows[3:],
            "duplicate completion": exact() + [exact()[-1]],
            "mixed kind": exact()[:3] + [event("rendered", 130, kind="delete")],
            "different connection": exact()[:2] + exact(epoch=2)[2:],
            "release on simple edit": exact() + [event("release", 105)],
            "preview on mesh": [{**row, "kind": "mesh"} for row in rows],
        }
        for name, events in cases.items():
            with self.subTest(case=name), self.assertRaises(ValueError):
                trace.summarize(events)

    def test_wrong_order_or_revision_never_credits_a_frame(self):
        cases = (
            (exact(), "transfer", {"ns": 99}),
            (exact(), "applied", {"ns": 109}),
            (exact(), "rendered", {"ns": 119}),
            (exact(), "rendered", {"revision": 7}),
            (preview(), "release", {"revision": 8}),
            (preview(), "release", {"ns": 109}),
            (preview(), "release", {"ns": 136}),
            (preview(), "preview_applied", {"ns": 109}),
            (preview(), "preview_rendered", {"ns": 160}),
            (preview(), "preview_rendered", {"revision": 9}),
            (preview(), "transfer", {"revision": 8}),
            (preview(), "applied", {"revision": 7}),
        )
        for rows, stage, override in cases:
            events = [{**row, **override} if row["stage"] == stage else row for row in rows]
            with self.subTest(stage=stage, override=override), self.assertRaises(ValueError):
                trace.summarize(events)
        advanced_without_preview = [{**row, "revision": 9} if row["stage"] != "input"
                                    else row for row in exact()]
        with self.assertRaisesRegex(ValueError, "invalid final revision"):
            trace.summarize(advanced_without_preview)


class TraceValidation(unittest.TestCase):
    def test_stamp_accepts_uint64_edges_and_defaults_to_monotonic_clock(self):
        with patch.object(trace, "monotonic_ns", return_value=17):
            self.assertEqual(event(ns=None)["ns"], 17)
        largest = (1 << 64) - 1
        data = event("transfer", largest, run=largest, epoch=largest, object=largest,
                     edit=largest, revision=largest, bytes=largest)
        self.assertEqual(data["v"], 1)
        self.assertEqual(data["bytes"], largest)
        self.assertEqual(event()["ns"], 0)

    def test_rejects_bad_values_without_echoing_sensitive_data(self):
        secret = "opaque-private-path"
        invalid = (
            {"v": True}, {"v": 2}, {"run": 0}, {"epoch": True}, {"edit": 3.0},
            {"object": -1}, {"revision": "8"}, {"revision": 1 << 64},
            {"ns": -1}, {"ns": 1 << 64}, {"bytes": False}, {"bytes": 1 << 64},
            {"bytes": 1}, {"destination": secret}, {"kind": []}, {"stage": secret},
            {"path": secret},
        )
        for overrides in invalid:
            with self.subTest(overrides=overrides), self.assertRaises(ValueError) as error:
                trace.summarize([{**event(), **overrides}])
            self.assertNotIn(secret, str(error.exception))


class TraceCLI(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory(dir=HERE, prefix="scratch-1162-")
        self.addCleanup(scratch.cleanup)
        self.folder = Path(scratch.name)

    def cli(self, *paths):
        return subprocess.run(
            [sys.executable, "-B", str(METRICS / "a126_baseline_trace.py"), *map(str, paths)],
            cwd=ROOT, capture_output=True, text=True, timeout=10,
        )

    def test_actual_subprocess_transfer_merges_independent_streams(self):
        sender = self.folder / "opaque-private-sender"
        receiver = self.folder / "opaque-private-receiver"
        payload = b"disposable room fixture"
        sender_rows = exact(count=len(payload))[:2]
        sender_data = "".join(json.dumps(row) + "\n" for row in sender_rows)
        sender.write_bytes(sender_data.encode("utf-8"))
        # Send actual bytes over the child pipe. Receiver verifies the bytes,
        # then publishes deterministic observations for the two callback stages.
        receiver_program = """
import json
from pathlib import Path
import sys

sys.path.insert(0, sys.argv[1])
from a126_baseline_trace import stamp

if sys.stdin.buffer.read() != b'disposable room fixture':
    sys.exit(1)
with Path(sys.argv[2]).open('w', encoding='utf-8') as stream:
    for stage, ns in (('applied', 120), ('rendered', 130)):
        stream.write(json.dumps(stamp(run=1, epoch=1, destination='unity', object=42,
                                      edit=1, revision=8, kind='mesh', stage=stage, ns=ns)) + '\\n')
"""
        subprocess.run([sys.executable, "-B", "-c", receiver_program, str(METRICS), str(receiver)],
                       input=payload, cwd=ROOT, check=True, timeout=10)
        receiver_data = receiver.read_bytes()
        result = self.cli(receiver, sender)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stderr, "")
        self.assertNotIn("opaque-private", result.stdout)
        self.assertEqual(json.loads(result.stdout), [dict(
            run=1, epoch=1, destination="unity", object=42, edit=1, revision=8,
            kind="mesh", bytes=len(payload), first_ns=30, final_ns=30,
            after_release_ns=None, preview_ns=None,
        )])
        self.assertEqual(sender.read_bytes(), sender_data.encode("utf-8"))
        self.assertEqual(receiver.read_bytes(), receiver_data)

    def test_canceled_edit_blocks_partial_cli_results_and_preserves_streams(self):
        completed = exact()
        canceled = exact(start=200, edit=2, revision=9)[:2]
        streams = {
            self.folder / "opaque-private-sender": completed[:2] + canceled,
            self.folder / "opaque-private-receiver": completed[2:],
        }
        originals = {
            path: "".join(json.dumps(row) + "\n" for row in rows).encode("utf-8")
            for path, rows in streams.items()
        }
        for path, raw in originals.items():
            path.write_bytes(raw)
        result = self.cli(*streams)
        self.assert_private_failure(result)
        self.assertEqual({path: path.read_bytes() for path in originals}, originals)

    def test_malformed_lines_and_bad_filenames_fail_closed(self):
        source = self.folder / "opaque-private-path"
        good = json.dumps(event()).encode("utf-8")
        bad_inputs = (
            good[:-1] + b', "ns": 0}\n',
            good + b"\n\n",
            good + b" trailing\n",
            good.replace(b'"ns": 0', b'"ns": NaN') + b"\n",
            b'{"opaque-private-data": ',
            b"\xff",
            good.decode("utf-8").encode("utf-16"),
            b"[" * 1500 + b"]" * 1500,
        )
        for contents in bad_inputs:
            with self.subTest(contents=contents[:80]):
                source.write_bytes(contents)
                self.assert_private_failure(self.cli(source))
        source.unlink()
        self.assert_private_failure(self.cli(source))
        self.assert_private_failure(self.cli("--opaque-private-arg"))

    def assert_private_failure(self, result):
        self.assertNotEqual(result.returncode, 0)
        self.assertEqual(result.stdout, "")
        self.assertNotIn("opaque-private", result.stderr)
        self.assertNotIn("Traceback", result.stderr)


if __name__ == "__main__":
    unittest.main()
