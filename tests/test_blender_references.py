# SPDX-License-Identifier: GPL-2.0-or-later
"""R4 return framing through the paired socket dispatcher and a real catalog receipt."""
import base64
import json
from pathlib import Path
import sys
from types import SimpleNamespace as NS
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tests/artist126/catalogblender"))
import test_catalog126 as fixture


class BlenderReferences(unittest.TestCase):
    def setUp(self):
        case = self.case = fixture.BlenderCatalog()
        self.addCleanup(case.doCleanups)
        case.setUp()
        hello = case.sync.hello("Blender 5.2", fixture.PEER, fixture.PAIR)
        self.assertIn("references127=1", json.loads(hello)["ll125"].split("|")[-1].split(","))
        case.mirror = case.sync.Mirror(fixture.PAIR, references=True)
        case.started()
        self.assertEqual(case.wire()[0]["action"], "ready")
        case.bpy.context = case.context
        case.context.view_layer = NS(objects=[])
        case.data.filepath = "scratch.blend"
        self.poll = dict(t="referencePoll127", **fixture.SCOPE, **case.peer, request="12", offset=0)
        self.row = dict(object="a", component="mesh", asset="mesh_b", visible=True,
                        world=[1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 3, 5, -4, 1],
                        positions=[0, 0, 0, 1, 0, 0, 0, 1, 0], triangles=[0, 1, 2],
                        layers=["Main"], collections=["壁" * 12000])

    def send(self, **updates):
        case = self.case
        stream = case.bridge._stream.Stream()
        stream.feed(json.dumps(dict(self.poll, **updates)).encode() + b"\n")
        case.mirror.dispatch(case.session, case.target, *stream.next_message())
        self.assertTrue(all(len(line) <= 4096 for line in case.session.outgoing.splitlines(keepends=True)))
        return case.wire()

    def test_utf8_continuation_is_immutable_partial_and_separately_padded(self):
        case = self.case
        with patch.object(case.bridge._snapshot, "reference_rows", return_value=[self.row]) as capture:
            lines = self.send()
            self.assertEqual(len(lines), 16)
            expected = json.loads(json.dumps(self.row))
            self.row["collections"] = []
            lines.extend(self.send(offset=32768))
            capture.assert_called_once()
            self.assertIsNone(case.mirror.reference_cache)
        data = bytearray()
        for line in lines:
            self.assertEqual(line["t"], "referenceChunk127")
            self.assertEqual(line["session"], case.peer["session"])
            self.assertEqual(line["peer"], fixture.PEER)
            self.assertEqual(line["request"], "12")
            self.assertEqual(line["offset"], len(data))
            chunk = base64.b64decode(line["data"], validate=True)
            self.assertEqual(len(chunk), min(2048, line["total"] - len(data)))
            data.extend(chunk)
        self.assertEqual(len(data), lines[0]["total"])
        self.assertEqual(json.loads(data), dict(complete=False, rows=[expected], deleted=[]))

    def test_stale_or_unsaved_poll_never_captures_or_cancels_recovery(self):
        case = self.case
        receipt = case.mirror.catalog.receipt
        with patch.object(case.bridge._snapshot, "reference_rows") as capture:
            for fields in (dict(peer="other"), dict(session="old"), dict(project="other"), dict(scene="new"),
                           dict(branch="other"), dict(offset=True), dict(offset=2048), dict(request="01"),
                           dict(request="0"), dict(request=str(2**64)), dict(bin=0)):
                self.assertFalse(self.send(**fields))
            case.mirror.references = False
            self.assertFalse(self.send())
            case.mirror.references = True
            case.data.filepath = ""
            self.assertFalse(self.send())
            capture.assert_not_called()
        self.assertIs(case.mirror.catalog.receipt, receipt)

    def test_scope_change_new_request_and_disconnect_revoke_old_bytes(self):
        case = self.case
        with patch.object(case.bridge._snapshot, "reference_rows", return_value=[self.row]):
            self.assertEqual(len(self.send()), 16)
            case.data.filepath = "other.blend"
            self.assertFalse(self.send(offset=32768))
            self.assertFalse(self.send())
            self.assertEqual(len(self.send(request="13")), 16)
            self.assertEqual(len(self.send(request="14")), 16)
            self.assertFalse(self.send(request="13", offset=32768))
            self.assertEqual(len(self.send(request="15")), 16)
            case.mirror.close()
            self.assertIsNone(case.mirror.reference_cache)
            self.assertFalse(self.send(request="15", offset=32768))

    def test_excess_rows_skipped_and_backpressure_never_queues_half_a_grant(self):
        case = self.case
        small = dict(self.row, collections=[])
        with patch.object(case.bridge._snapshot, "reference_rows", return_value=[self.row, small]):
            with patch.object(case.sync, "REFERENCE_LIMIT", 512):
                line, = self.send()
                self.assertEqual(json.loads(base64.b64decode(line["data"])),
                                 dict(complete=False, rows=[small], deleted=[]))
            pending = b"x" * 40000
            case.session.outgoing.extend(pending)
            case.mirror.dispatch(case.session, case.target, dict(self.poll, request="13"), b"")
            self.assertEqual(case.session.outgoing, pending)

    def test_destroyed_datablock_only_in_bound_session(self):
        case = self.case

        class Removed:
            @property
            def session_uid(self):
                raise ReferenceError("Object removed")

        with patch.object(case.bridge._snapshot, "reference_rows", return_value=[]):
            self.send()
            for obj in case.data.objects:
                obj.session_uid = id(obj)
            tracked = case.mirror.reference_objects
            tracked["a"] = (NS(session_uid=12), 12, "mesh_b")
            def document(ticket):
                line, = self.send(request=str(ticket))
                return json.loads(base64.b64decode(line["data"]))

            self.assertEqual(document(13)["deleted"], [])  # hidden but still alive
            tracked["a"] = (Removed(), 12, "mesh_b")
            self.assertEqual(document(14), dict(complete=False, rows=[], deleted=[
                dict(object="a", component="mesh", asset="mesh_b")]))
            case.mirror.close()
            self.assertFalse(tracked)

    def test_only_mirrored_geometry_yields_empty_partial_not_a_deletion(self):
        case = self.case
        case.context.view_layer.objects = [case.target._get(17)]
        case.context.view_layer.objects[0].mode = "OBJECT"
        case.context.evaluated_depsgraph_get = lambda: None
        case.scene.unit_settings = NS(system="NONE")
        with patch.object(case.bridge._snapshot, "bpy", case.bpy):
            line, = self.send()
        self.assertEqual(json.loads(base64.b64decode(line["data"])), dict(complete=False, rows=[], deleted=[]))


if __name__ == "__main__":
    unittest.main()
