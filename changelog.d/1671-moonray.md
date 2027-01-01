## 2026-12-31 (round 1671): Read MoonRay's WSL settings despite path warnings

**Fixed** A Windows path warning during startup could make Blendity report an unsupported processor and display the path in the MoonRay prompt. Blendity now reads the architecture, home folder and version separately from WSL warnings. Home folders with spaces keep their full names.

**Checked** Added regression cases for clean output, repeated warnings, missing values, ambiguous replies and unsupported processors. The hub runs the Windows and Linux checks and verifies the first-run prompt.

<!-- docs/USABILITY.md -->
append:
| The optional MoonRay prompt could display a Windows path warning as the processor type. (round 1671) | Fixed | Use the architecture reported by WSL and keep path warnings out of the prompt. |

<!-- docs/ARCHITECTURE.md -->
append:
| `moonray::parse_wsl_value` (`render/moonray.cpp`, round 1671) | Read one architecture, home folder or version from a successful WSL probe after filtering warnings. | External renderer discovery |

<!-- README -->
after: lightmaps and probes, Gaussian splats (PLY, SPZ, glTF).
On Windows, Blendity recognizes MoonRay in WSL even when WSL warns about unavailable Windows paths (round 1671).
