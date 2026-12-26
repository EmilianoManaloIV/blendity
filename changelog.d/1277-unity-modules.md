## 2026-12-25 (round 1277): Resolve built-in Unity modules in minimal projects

**Asked:** Make the Unity receiver work on a new project.

**Fixed (task 1277)**
- The package now declares its built-in audio, animation, physics and image conversion dependencies.

**Checked:** Built-in and URP scratch projects reached EditMode tests on Unity 2022.3.22f1. The pending HDR and URP volume replay failures are tracked separately.
