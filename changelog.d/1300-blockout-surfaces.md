## 2026-12-25 (round 1300): Keep Blockout test material paths stable

**Asked:** Resolve the Windows Bake and Unbake material regression.

**Fixed (task 1300)**
- The room test now gives each material its file stem and verifies the created name and path. Opening the Unbake dialog previously let the editor rename all four files to variants of Paint. All face and UV comparisons remain in place.

**Checked:** Reproduced 11 failures in 480 checks with win4. The revised test compiled with MSVC and passed Clang syntax checking. Joined rerun pending with Hub.
