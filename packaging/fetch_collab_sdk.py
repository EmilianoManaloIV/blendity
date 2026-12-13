#!/usr/bin/env python3
"""Stage the pinned upstream Windows x64 collaboration SDK in a new scratch directory."""
import argparse
import hashlib
from pathlib import Path
import shutil
import tempfile
import urllib.request
import zipfile

RELEASE = "libdatachannel-v0.25.0-windows-x64"
URL = f"https://github.com/paullouisageneau/libdatachannel/releases/download/v0.25.0/{RELEASE}.zip"
SHA256 = "9b7b0bc1446af329290adccde2bc17034991b09ec23321e64115ac8fd9330e52"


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
        with urllib.request.urlopen(URL, timeout=90) as response, archive.open("wb") as output:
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
        root.rename(dest)
    print(dest)


if __name__ == "__main__":
    main()
