## 2026-12-28 (round 1472): Keep the previous editor and project

**Asked:** Check packages before installing and recover an interrupted upgrade.

**Changed (task 1472, ADR 0033)**

- Give Windows releases distinct installer records, folders, shortcuts and scene handlers. Give each macOS bundle a versioned name on the disk image. A hidden relative link preserves the path used by the release checks.
- Check the local package against the release checksum before handing it to the installer. Register completed installs only.
- Offer a project copy before upgrading. Check the copy before recording completion and restore to a new folder so later edits survive.

**Checked:** Four offline package layout checks passed, including the mounted paths used by the release workflow. Native package runs and the C++ tests await coordinated verification.

<!-- README -->
after: [Releases](https://github.com/EmilianoManaloIV/blendity/releases) page. Macs with an Intel processor aren't supported.
Windows and macOS packages use versioned destinations so you can keep the previous editor installed.

<!-- docs/USABILITY.md -->
after: | Getting Blendity meant building it or unpacking CI artifacts.
| A new installer could replace an editor needed by an older project. | Windows uses a folder per version and the macOS disk image carries a versioned app (task 1472). |

<!-- docs/ARCHITECTURE.md -->
after: | `net::get`, `download`, `sha256`
| `hub_install::install`, `prepare_upgrade`, `restore_backup` (`core/hub_install.cpp`) | Check the package before installation and verify a project copy before recovery (task 1472) | Independent project copies | Side-by-side editor installations |
