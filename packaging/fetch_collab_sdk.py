#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Stage the pinned upstream Windows x64 collaboration SDK in a new scratch directory."""
import argparse
import hashlib
from pathlib import Path
import shutil
import tempfile
import time
import urllib.error
import urllib.request
import zipfile

RELEASE = "libdatachannel-v0.25.0-windows-x64"
URL = f"https://github.com/paullouisageneau/libdatachannel/releases/download/v0.25.0/{RELEASE}.zip"
SHA256 = "9b7b0bc1446af329290adccde2bc17034991b09ec23321e64115ac8fd9330e52"


# The upstream Windows archive omits the license for its pinned plog submodule.
PLOG_COMMIT = "94899e0b926ac1b0f4750bfbd495167b4a6ae9ef"
PLOG_LICENSE = f"https://raw.githubusercontent.com/SergiusTheBest/plog/{PLOG_COMMIT}/LICENSE"
PLOG_SHA256 = "e4d01796524cbc13b1571a1f0914823c6a23b316ba039e7014f47a4eef7fd4c3"


def _open_with_retry(url, timeout):
    for delay in (2, 4, None):
        try:
            return urllib.request.urlopen(url, timeout=timeout)
        except urllib.error.HTTPError as error:
            if error.code != 503:
                raise
            error.close()
            if delay is None:
                raise
        time.sleep(delay)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("destination", type=Path, help="new SDK prefix for BLENDITY_RTC_ROOT")
    args = parser.parse_args()
    dest = args.destination.resolve()
    if dest.exists():
        parser.error("the destination must be new")
    dest.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=dest.parent) as scratch:
        archive = Path(scratch) / "sdk.zip"
        with _open_with_retry(URL, timeout=90) as response, archive.open("wb") as output:
            shutil.copyfileobj(response, output)
        if hashlib.sha256(archive.read_bytes()).hexdigest() != SHA256:
            raise ValueError("upstream archive SHA-256 mismatch")
        with zipfile.ZipFile(archive) as package:
            package.extractall(scratch)
        root = Path(scratch) / RELEASE
        for required in ("bin/datachannel.dll", "lib/datachannel.lib", "include/rtc/rtc.h",
                         "LICENSE", "share/licenses/OpenSSL.txt"):
            if not (root / required).is_file():
                raise ValueError(f"missing SDK file: {required}")
        with _open_with_retry(PLOG_LICENSE, timeout=30) as response:
            notice = response.read(8192)
        if hashlib.sha256(notice).hexdigest() != PLOG_SHA256:
            raise ValueError("plog license SHA-256 mismatch")
        (root / "share/licenses/plog.txt").write_bytes(notice)
        root.rename(dest)
    print(dest)


if __name__ == "__main__":
    main()
