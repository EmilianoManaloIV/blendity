# 0199: Local motion library and isolated auditions

- **Status:** accepted for assigned scope
- **Date:** 2026-12-20
- **Requirements:** R-13

## Context
Animation assets bind to paths under one character. Artists need a way to evaluate a move before assigning or editing their own clips.

## Decision
Generate the two starter motions from original numeric poses on a single neutral humanoid. Use bounded local data packets with explicit authorship and license, limited canonical body roles and numeric keys. Never run scripts, follow links or use packet paths. The editor may open [Mixamo](https://www.mixamo.com/) by explicit user action. Its [FAQ](https://helpx.adobe.com/creative-cloud/faq/mixamo-faq.html) describes an Adobe ID workflow. Do not automate sign-in, fetch or redistribute those assets.

Isolate the pose preview from the scene. Use the existing [retargeter](../../src/scene/retarget.h) and mapped roles, including the user's manual corrections. Saving produces a new asset. Do not silently add a component or swap the active clip.

## Consequences
A preview is skeletal and does not run the original rig's IK, scripts or physics. No credentials or remote service are needed. A pack's attribution is a publisher declaration that the importing artist must verify.
