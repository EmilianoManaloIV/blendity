# SPDX-License-Identifier: GPL-2.0-or-later
"""Compile the editor-independent receiver and run its scratch-only CPU fixtures."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


class Receiver(unittest.TestCase):
    def test_mansion_transaction(self):
        here = Path(__file__).resolve().parent
        editor = here.parents[1] / "bridges/unity/com.blendity.livelink/Editor"
        with tempfile.TemporaryDirectory(dir=here) as temp:
            for source in (editor / "MansionTransaction.cs", editor / "MiniJson.cs",
                           here / "MansionTransactionTests.cs"):
                shutil.copyfile(source, Path(temp) / source.name)
            Path(temp, "Receiver.csproj").write_text("""<Project Sdk="Microsoft.NET.Sdk">
  <PropertyGroup>
    <TargetFramework>net8.0</TargetFramework>
    <OutputType>Exe</OutputType>
    <UseSharedCompilation>false</UseSharedCompilation>
    <NuGetAudit>false</NuGetAudit>
  </PropertyGroup>
</Project>""", encoding="utf-8")
            env = dict(os.environ, DOTNET_CLI_HOME=temp, DOTNET_NOLOGO="1",
                       DOTNET_CLI_TELEMETRY_OPTOUT="1", TEMP=temp, TMP=temp)
            subprocess.run(["dotnet", "run", "--project", "Receiver.csproj"],
                           cwd=temp, env=env, check=True)


if __name__ == "__main__":
    unittest.main()
