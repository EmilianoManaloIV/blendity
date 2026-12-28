# SPDX-License-Identifier: GPL-2.0-or-later
from pathlib import Path
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
UE = ROOT / "bridges/unreal/BlendityLiveLink/Source/BlendityLiveLink/Private"
ART = ROOT / "src/editor/artist126"


def build(exe):
    subprocess.run(["clang++", "-std=c++17", "-D_CRT_SECURE_NO_WARNINGS", "-Isrc", "-I", UE, "-I", UE.parent / "Public",
                    HERE / "join.cpp", UE / "BlendityLinkProtocol.cpp", "src/scene/ll125/ll125_protocol.cpp",
                    ART / "identity/a126_identity.cpp", ART / "identity/a126_identity_revision.cpp", ART / "deletion/a126_deletion_source.cpp",
                    ART / "deletion/a126_deletion_policy.cpp", "-o", exe], cwd=ROOT, check=True)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as temp:
        exe = Path(temp) / "join.exe"
        build(exe)
        subprocess.run([exe], check=True)
        subprocess.run([sys.executable, "-B", HERE / "blender.py", exe], check=True)
        subprocess.run(["pwsh", "-NoProfile", "-File", HERE / "unity.ps1", exe], check=True)
        subprocess.run(["pwsh", "-NoProfile", "-File", ROOT / "bridges/unity/RecoveryCheck/Run.ps1"], check=True)
        subprocess.run([sys.executable, "-B", HERE / "godot_static.py", exe], check=True)
        print("No native engine acceptance.")
