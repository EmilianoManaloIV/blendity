#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
set -euo pipefail
mkdir clean
git archive HEAD bridges tools tests/fixtures/livelink_stream.bin | tar -xf - -C clean
cd clean
python tools/unity_meta.py --check
python tools/test_package_bridges.py
python tools/package_bridges.py --joined --out dist/bridges
