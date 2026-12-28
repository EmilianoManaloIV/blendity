# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline end-to-end checks for staging the Windows collaboration SDK."""
from contextlib import redirect_stderr, redirect_stdout
import hashlib
import importlib.util
import io
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import call, patch
from urllib.error import HTTPError, URLError
import zipfile

script = Path(__file__).resolve().parents[1] / "packaging/fetch_collab_sdk.py"
spec = importlib.util.spec_from_file_location("fetch_collab_sdk", script)
sdk = importlib.util.module_from_spec(spec)
spec.loader.exec_module(sdk)

FILES = ("bin/datachannel.dll", "lib/datachannel.lib", "include/rtc/rtc.h",
         "LICENSE", "share/licenses/OpenSSL.txt")
NOTICE = sdk.PLOG_LICENSE.read_bytes()
ARCHIVE = call(sdk.URL, timeout=90)


def archive(omit=None):
    data = io.BytesIO()
    with zipfile.ZipFile(data, "w") as package:
        for name in FILES:
            if name != omit:
                package.writestr(f"{sdk.RELEASE}/{name}", name.encode())
    return data.getvalue()


def unavailable(url):
    return HTTPError(url, 503, "Backend.max_conn reached", {}, io.BytesIO())


class FetchSDK(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.parent = Path(scratch.name).resolve()
        self.dest = self.parent / "sdk"
        self.zip = archive()

    def stage(self, responses, opens, delays=()):
        def wait(seconds):
            previous = responses[request.call_count - 1]
            self.assertTrue(previous.closed, "close HTTP error before sleeping")

        output = io.StringIO()
        with patch.object(sys, "argv", [str(script), str(self.dest)]), \
                patch.object(sdk, "SHA256", hashlib.sha256(self.zip).hexdigest()), \
                patch("urllib.request.urlopen", side_effect=responses) as request, \
                patch("time.sleep", side_effect=wait) as sleep, redirect_stdout(output):
            try:
                sdk.main()
            finally:
                self.assertEqual(request.call_args_list, opens)
                self.assertEqual(sleep.call_args_list, [call(n) for n in delays])
                self.assertEqual(list(self.parent.iterdir()), [self.dest] if self.dest.exists() else [])
        self.assertEqual(output.getvalue().strip(), str(self.dest))
        for name in FILES:
            self.assertEqual((self.dest / name).read_bytes(), name.encode())
        self.assertEqual((self.dest / "share/licenses/plog.txt").read_bytes(), NOTICE)

    def test_success_without_delay(self):
        self.stage([io.BytesIO(self.zip)], [ARCHIVE])

    def test_archive_backoff(self):
        self.stage([unavailable(sdk.URL), unavailable(sdk.URL), io.BytesIO(self.zip)],
                   [ARCHIVE] * 3, [2, 4])

    def test_exhaustion_propagates_last_error(self):
        errors = [unavailable(sdk.URL) for _ in range(3)]
        with self.assertRaises(HTTPError) as caught:
            self.stage(errors, [ARCHIVE] * 3, [2, 4])
        self.assertIs(caught.exception, errors[-1])
        self.assertTrue(all(error.closed for error in errors))
        self.assertFalse(self.dest.exists())

    def test_missing_or_changed_notice_blocks_staging(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "license"
            with patch.object(sdk, "PLOG_LICENSE", path):
                with self.assertRaises(FileNotFoundError):
                    self.stage([io.BytesIO(self.zip)], [ARCHIVE])
                path.write_bytes(NOTICE + b"changed")
                with self.assertRaisesRegex(ValueError, "license SHA-256"):
                    self.stage([io.BytesIO(self.zip)], [ARCHIVE])
        self.assertFalse(self.dest.exists())

    def test_other_open_errors_are_final(self):
        gateway = HTTPError(sdk.URL, 502, "gateway", {}, io.BytesIO())
        self.addCleanup(gateway.close)
        for error in (gateway, URLError("offline")):
            with self.subTest(error=error), self.assertRaises(type(error)) as caught:
                self.stage([error], [ARCHIVE])
            self.assertIs(caught.exception, error)
            self.assertFalse(self.dest.exists())

    def test_503_during_body_read_is_final(self):
        response = io.BytesIO()
        error = unavailable(sdk.URL)
        self.addCleanup(error.close)
        with patch.object(response, "read", side_effect=[b"partial", error]), self.assertRaises(HTTPError):
            self.stage([response], [ARCHIVE])
        self.assertTrue(response.closed)
        self.assertFalse(self.dest.exists())

    def test_reject_invalid_payloads_without_retry(self):
        with self.assertRaisesRegex(ValueError, "archive SHA-256"):
            self.stage([io.BytesIO(b"corrupt")], [ARCHIVE])
        self.zip = b"not a zip"
        with self.assertRaises(zipfile.BadZipFile):
            self.stage([io.BytesIO(self.zip)], [ARCHIVE])
        for name in FILES:
            self.zip = archive(omit=name)
            with self.subTest(missing=name), self.assertRaisesRegex(ValueError, "missing SDK file"):
                self.stage([io.BytesIO(self.zip)], [ARCHIVE])
        self.assertFalse(self.dest.exists())

    def test_local_rename_failure_cleans_scratch(self):
        with patch.object(Path, "rename", side_effect=PermissionError), self.assertRaises(PermissionError):
            self.stage([io.BytesIO(self.zip)], [ARCHIVE])
        self.assertFalse(self.dest.exists())

    def test_existing_destination_is_untouched(self):
        self.dest.mkdir()
        marker = self.dest / "keep"
        marker.write_bytes(b"original")
        with redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as caught:
            self.stage([], [])
        self.assertEqual(caught.exception.code, 2)
        self.assertEqual(marker.read_bytes(), b"original")


if __name__ == "__main__":
    unittest.main()
