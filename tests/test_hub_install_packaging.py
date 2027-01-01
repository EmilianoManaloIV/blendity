# SPDX-License-Identifier: GPL-2.0-or-later
"""Check package destinations without running setup or publishing artifacts."""
from pathlib import Path
import shlex
import unittest

PACKAGING = Path(__file__).resolve().parents[1] / "packaging"


class InstallPaths(unittest.TestCase):
    def test_windows_distinct_install_and_removal(self):
        script = (PACKAGING / "windows/blendity.iss").read_text()
        for version in ("1.2.6", "1.2.7"):
            expanded = script.replace("{#AppVersion}", version)
            self.assertIn(f"AppId=Blendity-{version}\n", expanded)
            self.assertIn(r"DefaultDirName={autopf}\Blendity-" + version + "\n", expanded)
            for shortcut in ("autoprograms", "autodesktop"):
                self.assertIn('Name: "{' + shortcut + '}\\Blendity ' + version + '"', expanded)
            self.assertIn(f"if DefaultApp = 'Blendity.Scene.{version}' then", expanded)
            self.assertNotIn("uninsdeletevalue ", expanded)

    def test_windows_smoke_follows_versioned_install_and_opener(self):
        workflow = (PACKAGING.parent / ".github/workflows/release.yml").read_text()
        self.assertIn('/Programs/Blendity-$VERSION"', workflow)
        self.assertIn(r'Blendity.Scene.$VERSION\shell\open\command', workflow)
        self.assertIn(r'! reg query "HKCU\Software\Classes\Blendity.Scene.$VERSION"', workflow)
        self.assertIn('grep -Fi "Blendity.Scene.$VERSION"', workflow)

    def test_mac_drag_target_keeps_previous_bundle(self):
        script = (PACKAGING / "macos/make_dmg.sh").read_text()
        self.assertIn('cp -R "$APP" "$STAGE/Blendity $VERSION.app"', script)
        self.assertIn('ln -s /Applications "$STAGE/Applications"', script)
        self.assertIn('-srcfolder "$STAGE"', script)

    def test_mounted_release_checks_reach_the_versioned_mac_app(self):
        script = (PACKAGING / "macos/make_dmg.sh").read_text()
        workflow = (PACKAGING.parent / ".github/workflows/release.yml").read_text()
        mount = workflow.split("-mountpoint /tmp/blendity", 1)[1].split("hdiutil detach", 1)[0]
        # The link must stay relative when hdiutil relocates the staged tree.
        stage = script.split('mkdir -p "$STAGE"', 1)[1].split("hdiutil create", 1)[0]
        commands = [shlex.split(line, comments=True) for line in stage.splitlines()]
        bundle = "Blendity $VERSION.app"
        alias = "$STAGE/Blendity.app"
        self.assertIn(["cp", "-R", "$APP", "$STAGE/" + bundle], commands)
        self.assertIn(["ln", "-s", bundle, alias], commands)
        self.assertIn(["chflags", "-h", "hidden", alias], commands)
        self.assertIn("test -f /tmp/blendity/Blendity.app/Contents/Resources/licenses/"
                      "libdatachannel/OpenSSL.txt", mount)
        self.assertIn("/tmp/blendity/Blendity.app/Contents/MacOS/Blendity --headless-screenshot", mount)

    def test_linux_unpacks_beside_previous_editor(self):
        script = (PACKAGING / "linux/make_packages.sh").read_text()
        self.assertIn('STAGE="build/package/blendity-$VERSION-linux-x86_64"', script)
        self.assertIn('tar -C build/package -czf "$OUT/blendity-$VERSION-linux-x86_64.tar.gz" '
                      '"blendity-$VERSION-linux-x86_64"', script)
        self.assertIn('"$APPDIR" "$OUT/Blendity-$VERSION-x86_64.AppImage"', script)


if __name__ == "__main__":
    unittest.main()
