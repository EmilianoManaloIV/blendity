# 1671 Accurate first-run MoonRay detection
- **Status:** in review
- **Authorization:** Owner requested fixes during the desktop audit. Local only.
- **Decision:** ADR 0041, retain external renderer and optional install.
## Reproduction
Fresh Windows profile Mouse1671, open UVFloor1660, Welcome > Start. MoonRay notice reports that WSL runs a path translation warning instead of x86_64 and prints a private path. WSL uname -m succeeds with x86_64 alongside warnings on stderr. sys::run_capture combines the two streams.
## Ownership
| Role | Files |
| --- | --- |
| Implementer | src/render/moonray.cpp, src/render/moonray.h if needed, tests/test_render.cpp, changelog.d/1671-moonray.md |
| Hub | This spec, builds, desktop verification and deployment |
No shared writers. No global process changes.
## Acceptance
Successful WSL probe reads actual architecture, home and installed version despite warning lines. Avoid treating diagnostics as paths, architecture or version and never leak them into first-run text. Preserve failed and incompatible architecture handling. Use a constrained helper for single value probes, leave installer, removals and rendering untouched. Cover warning plus value, empty and warning-only, CRLF, clean and unsupported output, spaces in home. Do not install or change WSL. Hub runs Windows Full/Lite and Linux MoonRay tests plus fresh profile UI.

## Evidence
Windows Full and Lite each passed 14 new assertions, 16 related WSL checks, 563 projection checks and 31 notification checks. See local-build/verification/audit1650/*-1671.log. The independent tester reproduced eight warnings with a valid architecture and home. Source review approved E13EAF14 / D0991F3B / 87A0CF8F. Added the requested README fragment. Fresh profile Mouse1671b on Full opened the same scratch gallery. After Welcome > Start, the status bar showed MoonRay v2026.29.1 found in WSL. No install, removal or WSL setting changes.
Linux filtered runs passed with 1,219 and 1,220 checks including harness checks. See linux1671.log.
