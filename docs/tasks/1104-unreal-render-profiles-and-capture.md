# 1104: Unreal render profiles and capture

- **Status:** in review
- **Authorization:** owner-approved 1.2.5 plan, Hub 1104, base 439a18a3
- **Requirements:** R-05 physical framing, R-10 post, R-11 native GI, Q-03 tests, Q-04/Q-06 bounded on demand, Q-05 no scene edits. R-06 import/export unchanged.
- **Decisions:** ADR 0123, 0134 and 0216 (1068)
- **Implementation:** implementer
- **PR:** Hub only

## Goal
Capture the selected Unreal camera with explicit physical framing and native lighting for comparison.

## Scope
Local editor action on an isolated render target, explicit profile and crop, manual exposure, native fog and post. No automatic peer action, changes to authored cameras, project settings, imported assets, bake or legacy protocol.

## Likely files
LinkRender.cpp in the Unreal plugin, tools/ll125/tests/1104 and matching fragment.

## Acceptance criteria
1. Portrait, landscape and cinematic gates use sensor and focal length or ortho width and crop the resulting pixels.
2. Lumen, static and path views check capabilities and report missing hardware. Reject invalid input before rendering. Keep previous captures on failure or cancellation.
3. Record applied framing and limitations with each image. Never count incomplete data as parity. Preserve camera and world through repeated requests.

## Tests and checks to run
CPU framing, validation, rejection and recovery fixtures. Hub to run Unreal editor in a copy with known landmarks, static bake, Lumen, hardware path tracing, unsupported RHI, cancel/reopen and responsiveness checks. Joined suites per ADR 0134. No geometry changes.

## Risks and edge cases
Missing shaders, local post overrides, GPU readback, changing levels and temporal accumulation. No assumptions about bake validity or cross-engine tonemapping.

## Documentation to update
changelog.d/1104-unreal-render-profiles-and-capture.md

## Outcome
Independent CPU fixtures passed. Run Blendity.LiveLink.Render.Framing and the tools/ll125/tests/1104 marker procedure on the joined UE build. Display previews only. ADR 0216 excludes path bloom and vignette translation. The report includes engine, adapter, local frame and PNG digest. Missing source clock, pose identity, seed and transform evidence blocks a complete LookCapture. No linear/depth comparison or renderer parity evidence.
