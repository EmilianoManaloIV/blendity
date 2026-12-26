# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline relay controls. Doubles exercise orchestration, never count as native proof."""

from contextlib import nullcontext
from io import BytesIO
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch


ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "tools/artist126/hub/transfer1413"))
import transfer as t


HELLO = dict(t="client", app="Unity test", caps=["lightmaps"],
             ll125="1|peer|ready|assets=1,transport=1,ack=1")
PASS = (b"[ ok ] 1407: reusable, ordinary and baked Live Link geometry keeps mirrored checker tangent splits\n"
        b"[ ok ] 1407: reusable Live Link geometry keeps its payload and mesh eligibility limits\n"
        b"100 checks, 0 failed\n")


def wire(value):
    return json.dumps(value).encode() + b"\n"


def event(label, value):
    data = value if isinstance(value, bytes) else wire(value).strip()
    return b"1413 " + label + b" " + data.hex().encode() + b"\n"


class Driver:
    pid = 42

    def __init__(self, data):
        self.stdin = BytesIO()
        self.stdout = BytesIO(data)

    def wait(self, timeout):
        return 0


class Client:
    def __init__(self, data):
        self.data = data
        self.sent = []

    def settimeout(self, timeout):
        pass

    def makefile(self, mode):
        return BytesIO(self.data)

    def sendall(self, data):
        self.sent.append(json.loads(data.split(b"\n")[0])["t"])


class TransferTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()

    def test_fresh_embedded_package_only(self):
        root = self.root / "fresh"
        t.stage(root)
        package = root / "project/Packages" / t.BRIDGE.name
        self.assertEqual(t.hashes(package), {**t.hashes(t.BRIDGE), "Editor/Checker1413.cs": t.digest(t.PROBE)})
        with self.assertRaises(FileExistsError):
            t.stage(root)
        with self.assertRaises(ValueError):
            t.stage(root / "project/nested")

    def test_no_downgrade(self):
        for change in (dict(pair126="p"), dict(caps=[]),
                       *(dict(ll125=HELLO["ll125"].replace(key, "bad"))
                         for key in ("assets=1", "transport=1", "ack=1", "ready"))):
            with self.subTest(change=change), self.assertRaises(ValueError):
                t.hello_peer(dict(HELLO, **change))

    def test_no_silent_or_partial_pass(self):
        for bad in (b"", PASS.replace(b"[ ok ]", b"[FAIL]"), PASS.split(b"\n", 1)[1],
                    PASS.replace(b"100 checks", b"0 checks"), PASS.replace(b"0 failed", b"1 failed")):
            with self.assertRaises(ValueError):
                t.sender_passed(bad)

    def exercise(self, mode, **change):
        binding = dict(peer="peer", scene="checker", session=mode)
        out = (event(b"session", dict(binding, t="ll125", v=1, ready=True)) + event(b"owner", 12) +
               event(b"ordinary", b"glTF1") + event(b"chart", b"glTF2"))
        replies = wire(HELLO)
        for rev, status in enumerate(["rejected", "applied"] if mode == "retry" else ["applied"], 1):
            for offset in range(2):
                out += event(b"chunk", dict(binding, t="ll125_chunk", offset=offset, raw=1, total=2,
                                            key="assets/12", rev=str(rev))) + event(b"bytes", b"a")
            out += event(b"receipt", rev)
            ack = dict(binding, t="ll125_ack", v=1, feature="assets", owner="12", revision=str(rev), status=status)
            replies += wire(dict(ack, **change))
        client = Client(replies)
        driver = Driver(out + PASS)
        guid = str(list(t.ORDERS).index(mode) + 1) * 32

        def observe(path, editor, timeout):
            count, owner, rev = path.with_suffix("").read_text().split()
            self.assertEqual(int(count), len(client.sent))
            self.assertEqual(owner, "12")
            path.write_text(guid)

        with patch.object(t, "budget", return_value=2), patch.object(t, "child", return_value=nullcontext(driver)), \
                patch.object(t, "wait", side_effect=observe):
            case = t.relay(self.root, mode, client, None, Path("stand-in"))
        self.assertEqual(client.sent[:2], ["object", "ll125"])
        self.assertEqual(client.sent[2], "ll125_chunk" if mode == "asset" else "mesh")
        self.assertEqual(client.sent[-3:], ["lightmap", "lightmapbind", "mesh"])
        self.assertEqual(client.sent.count("ll125_chunk"), 4 if mode == "retry" else 2)
        return case

    def test_both_orders_fresh_retry_and_evidence(self):
        cases = {mode: self.exercise(mode) for mode in t.ORDERS}
        exe = self.root / "unity.log"
        exe.write_text("offline")
        record = dict(cases=cases, bridge=t.hashes(t.BRIDGE), probe=t.digest(t.PROBE),
                      sender=t.digest(exe), unity=t.digest(exe), evidence=t.evidence(self.root))
        t.publish(self.root / "receipt.json", record)
        t.verify(self.root, exe, exe)
        (self.root / "retry-chart.ok").write_text("a" * 32)
        with self.assertRaisesRegex(ValueError, "evidence drift"):
            t.verify(self.root, exe, exe)
        record["evidence"] = t.evidence(self.root)
        (self.root / "receipt.json").write_text(json.dumps(record))
        with self.assertRaisesRegex(ValueError, "identity"):
            t.verify(self.root, exe, exe)

    def test_wrong_session(self):
        with self.assertRaisesRegex(ValueError, "wrong receipt"):
            self.exercise("ordinary", session="stale")

    def test_stale_receipt(self):
        with self.assertRaisesRegex(ValueError, "wrong receipt"):
            self.exercise("retry", revision="1")

    def test_silent_acceptance_of_edited_mesh(self):
        with self.assertRaisesRegex(ValueError, "wrong receipt"):
            self.exercise("retry", status="applied")

    @unittest.skipUnless(t.shutil.which("pwsh"), "PowerShell with Roslyn required")
    def test_rejection_preserves_every_corner_before_restoring_the_edit(self):
        probe = t.PROBE.read_text(encoding="utf-8")
        self.assertIn("mesh.uv = RestoreEdit(mesh.uv, clean);", probe)
        method = probe[probe.index("static Vector2[] RestoreEdit("):probe.index("static IEnumerator Cases(")]
        code = """
using System;
using System.Linq;
public static class RejectControl {
    struct Vector2 {
        public int value;
        public static Vector2 one => new Vector2 { value = 1 };
    }
    static void Require(bool ok, string message) { if (!ok) throw new InvalidOperationException(message); }
""" + method + """
    public static void Run() {
        var clean = new Vector2[6];
        for (int corner = 0; corner < 6; ++corner) {
            var observed = new Vector2[6];
            observed[0] = Vector2.one;
            observed[corner].value = 2;
            var before = observed.ToArray();
            try { RestoreEdit(observed, clean); throw new Exception("missed damage " + corner); }
            catch (InvalidOperationException) {}
            if (!observed.SequenceEqual(before)) throw new Exception("edited before checking");
        }
        var intact = new Vector2[6];
        intact[0] = Vector2.one;
        if (RestoreEdit(intact, clean) != intact || !intact.SequenceEqual(clean))
            throw new Exception("restore did not use observed values");
    }
}
"""
        script = "$ErrorActionPreference='Stop'\nAdd-Type -TypeDefinition @'\n" + code + "'@\n[RejectControl]::Run()"
        result = t.subprocess.run(["pwsh", "-NoProfile", "-NonInteractive", "-Command", script],
                                  capture_output=True, text=True, timeout=30)
        self.assertEqual(result.returncode, 0, result.stderr)
