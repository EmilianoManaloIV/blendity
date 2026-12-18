# 0177: Capture Curve deformation in piece space

- **Status:** accepted under the owner's Curve modifier assignment, amending ADR 0138 decision 4
- **Date:** 2026-12-18
- **Requirements:** R-02, B-02, B-05

## Context
ADR 0138 excluded Curve because a worker cannot follow an object reference. Task 0774 captures
length for an Array. Bending a piece also requires the path's position, orientation and point data.

## Decision
Capture the authored Curve and its transform relative to the logical piece. Sample once per shared
modifier on the worker after a cache miss. Reuse the ordinary
Curve deformation routine, including its frame convention. Key the stack by target identity,
curve content and full relative matrix. Key capture failures separately and refuse unusable paths.

## Consequences
A path edit can rebuild a piece even when length stays constant. Sampling costs time and storage
per snapshot. Reading authored points avoids recursive stack evaluation and requires no file format change.
