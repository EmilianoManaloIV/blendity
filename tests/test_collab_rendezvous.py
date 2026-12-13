# SPDX-License-Identifier: GPL-2.0-or-later
"""Run with py -B tests/test_collab_rendezvous.py [--adapter path-to-standalone-probe]."""
import argparse
import concurrent.futures
import http.client
import os
import pathlib
import shutil
import ssl
import tempfile
import subprocess
import sys
import threading
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / "tools"))
from collab_rendezvous import Handler, Mailbox, Server, SDP_LIMIT, REQUEST_LIFE, ROOM_IDLE, REQUEST_LIMIT, ROOM_LIMIT

OFFER = b"v=0\r\ns=-\r\nm=application 9 UDP/DTLS/SCTP webrtc-datachannel\r\n"
ANSWER = OFFER.replace(b"\r\n", b"\n") + b"a=test: trailing spaces  \n"
ADAPTER = None
EDITOR_TEST = None


class MailTests(unittest.TestCase):
    def setUp(self):
        self.now = 0
        self.server = Server(0, Mailbox(lambda: self.now))
        self.thread = threading.Thread(target=self.server.serve_forever, kwargs={"poll_interval": .02})
        self.thread.start()
        self.addCleanup(self.shutdown)
        self.root = "/v1/rooms"

    def shutdown(self):
        self.server.shutdown()
        self.thread.join()
        self.server.server_close()

    def http(self, method, path, data=None, key="", **headers):
        client = http.client.HTTPConnection(*self.server.server_address, timeout=5)
        try:
            if key:
                headers["Authorization"] = "Bearer " + key
            client.request(method, path, data, headers)
            response = client.getresponse()
            return response.status, response.read()
        finally:
            client.close()

    def allocate(self, path):
        code, data = self.http("POST", path)
        self.assertEqual(code, 201)
        self.assertRegex(data, rb"^[0-9a-f]{32}\n[0-9a-f]{64}$")
        return data.decode().split("\n")

    def pair(self):
        rid, host = self.allocate(self.root)
        room = self.root + "/" + rid
        qid, guest = self.allocate(room + "/requests")
        return room, room + "/requests/" + qid, host, guest

    def test_round_trip_preserves_both_descriptions_and_retries(self):
        room, entry, host, guest = self.pair()
        self.assertEqual(self.http("GET", room + "/next", key=host)[1], entry[-32:].encode())
        self.assertEqual(self.http("GET", entry + "/offer", key=guest), (204, b""))
        self.assertEqual(self.http("PUT", entry + "/answer", ANSWER, guest)[0], 409)
        exact = OFFER.ljust(SDP_LIMIT, b" ")
        for _ in range(2):
            self.assertEqual(self.http("PUT", entry + "/offer", exact, host)[0], 200)
        self.assertEqual(self.http("GET", room + "/next", key=host)[0], 204)
        self.assertEqual(self.http("GET", entry + "/offer", key=guest), (200, exact))
        self.assertEqual(self.http("PUT", entry + "/offer", ANSWER, host)[0], 409)
        self.assertEqual(self.http("PUT", entry + "/answer", ANSWER, guest)[0], 200)
        self.assertEqual(self.http("GET", entry + "/answer", key=host), (200, ANSWER))
        self.assertEqual(self.http("DELETE", entry, key=host)[0], 200)
        self.assertEqual(self.http("GET", entry + "/offer", key=guest)[0], 404)
        self.assertEqual(self.http("DELETE", room, key=host)[0], 200)
        self.assertEqual(self.http("POST", room + "/requests")[0], 404)

    def test_guest_credentials_are_scoped_to_one_request(self):
        room, entry, host, guest = self.pair()
        _, other = self.allocate(room + "/requests")
        for method, path, key, body in [
            ("GET", room + "/next", guest, None), ("DELETE", room, guest, None),
            ("GET", entry + "/offer", other, None), ("GET", entry + "/answer", guest, None),
            ("DELETE", entry, guest, None), ("PUT", entry + "/offer", guest, OFFER),
            ("PUT", entry + "/answer", host, ANSWER), ("GET", entry + "/offer", "", None)
        ]:
            with self.subTest(method=method, path=path):
                self.assertEqual(self.http(method, path, body, key)[0], 403)

    def test_bad_messages_and_lengths(self):
        room, entry, host, _ = self.pair()
        for body in [b"", b'{"project": "data"}', OFFER + b"\0"]:
            self.assertEqual(self.http("PUT", entry + "/offer", body, host)[0], 400)
        self.assertEqual(self.http("PUT", entry + "/offer", b"x" * (SDP_LIMIT + 1), host)[0], 413)
        self.assertEqual(self.http("POST", room + "/requests", b"password")[0], 400)
        self.assertEqual(self.http("POST", self.root, **{"Transfer-Encoding": "chunked"})[0], 400)
        self.assertEqual(self.http("POST", self.root, **{"Content-Length": "-1"})[0], 400)
        self.assertEqual(self.http("POST", self.root + "?session=other")[0], 404)

    def test_fixed_request_lifetime_and_host_idle_expiry(self):
        room, entry, host, guest = self.pair()
        self.now = REQUEST_LIFE - 1
        self.assertEqual(self.http("PUT", entry + "/offer", OFFER, host)[0], 200)
        self.now += 1
        self.assertEqual(self.http("GET", entry + "/offer", key=guest)[0], 404)
        self.now = ROOM_IDLE - 1
        self.assertEqual(self.http("GET", room + "/next", key=host)[0], 204)
        self.now += ROOM_IDLE - 1
        self.assertEqual(self.http("POST", room + "/requests")[0], 201)
        self.now += 1
        self.assertEqual(self.http("POST", room + "/requests")[0], 404)

    def test_parallel_requests_respect_capacity_and_release(self):
        room, entry, host, _ = self.pair()
        with concurrent.futures.ThreadPoolExecutor(4) as pool:
            results = list(pool.map(lambda _: self.http("POST", room + "/requests"), range(REQUEST_LIMIT + 4)))
        ids = [body[:32] for code, body in results if code == 201]
        self.assertEqual(len(set(ids)), REQUEST_LIMIT - 1)
        self.assertEqual(sum(code == 429 for code, _ in results), 5)
        self.assertEqual(self.http("DELETE", entry, key=host)[0], 200)
        self.assertEqual(self.http("POST", room + "/requests")[0], 201)
        for _ in range(ROOM_LIMIT - 1):
            self.allocate(self.root)
        self.assertEqual(self.http("POST", self.root)[0], 429)

    def test_native_redirect_refused(self):
        if not ADAPTER:
            self.skipTest("supply --adapter")
        targets = []

        class Redirect(Handler):
            def do_POST(self):
                targets.append(self.path)
                self.send_response(307)
                self.send_header("Location", "/redirected")
                self.end_headers()

        self.server.RequestHandlerClass = Redirect
        origin = "http://127.0.0.1:" + str(self.server.server_port)
        subprocess.run([ADAPTER, origin, "--refuse"], check=True, timeout=10)
        self.assertEqual(targets, ["/v1/rooms"])

    def test_native_certificate_validation(self):
        openssl = os.environ.get("BLENDITY_TEST_OPENSSL") or shutil.which("openssl")
        if not (ADAPTER or EDITOR_TEST) or not openssl:
            self.skipTest("requires --adapter or --editor and openssl for a temporary loopback certificate")
        origin = "https://127.0.0.1:" + str(self.server.server_port)
        with tempfile.TemporaryDirectory() as directory:
            cert = str(pathlib.Path(directory) / "cert.pem")
            key = str(pathlib.Path(directory) / "key.pem")
            subprocess.run([openssl, "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "1",
                            "-subj", "/CN=localhost", "-addext", "subjectAltName=IP:127.0.0.1",
                            "-out", cert, "-keyout", key], check=True, capture_output=True)
            context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
            context.load_cert_chain(cert, key)

            class TLS(Handler):
                def setup(self):
                    self.request.settimeout(5)
                    self.request = context.wrap_socket(self.request, server_side=True, do_handshake_on_connect=False)
                    try:
                        self.request.do_handshake()
                        super().setup()
                    except BaseException:
                        self.request.close()
                        raise

                def finish(self):
                    try:
                        super().finish()
                    finally:
                        self.request.close()

            self.server.RequestHandlerClass = TLS
            # The client's expected rejection aborts the first handshake.
            self.server.handle_error = lambda request, address: None
            if ADAPTER:
                subprocess.run([ADAPTER, origin, "--refuse"], check=True, timeout=15)
                self.assertFalse(self.server.mailbox.rooms)
            if os.name != "nt":
                env = dict(os.environ, CURL_CA_BUNDLE=cert, NO_PROXY="127.0.0.1")
                if ADAPTER:
                    subprocess.run([ADAPTER, origin], env=env, check=True, timeout=45)
                if EDITOR_TEST:
                    root = pathlib.Path(directory)
                    for name in ("project", "prefs", "cache", "trash", "tmp"):
                        (root / name).mkdir()
                    env.update(BLENDITY_TEST_RENDEZVOUS_ORIGIN=origin, BLENDITY_PROJECT=str(root / "project"),
                               BLENDITY_PREFS_DIR=str(root / "prefs"), BLENDITY_CACHE_DIR=str(root / "cache"),
                               BLENDITY_TRASH=str(root / "trash"), TMPDIR=str(root / "tmp"))
                    subprocess.run([EDITOR_TEST, "--group", "collaboration"], env=env, check=True, timeout=120)

    def test_native_adapter(self):
        if not ADAPTER:
            self.skipTest("supply --adapter for native loopback and pump checks")
        origin = "http://127.0.0.1:" + str(self.server.server_port)
        subprocess.run([ADAPTER, origin], check=True, timeout=45)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(add_help=False)
    parser.add_argument("--adapter")
    parser.add_argument("--editor", help="Linux joined blendity_tests executable")
    args, remaining = parser.parse_known_args()
    ADAPTER = args.adapter
    EDITOR_TEST = args.editor
    unittest.main(argv=[sys.argv[0], *remaining])
