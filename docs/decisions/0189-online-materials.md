# 0189: Opt-in online materials

- **Status:** accepted for the assigned scope
- **Date:** 2026-12-20
- **Requirements:** R-04

## Context
Artists want internet previews and royalty-free textures inside the editor. Provider terms for assets and API use differ.

## Decision
Use the public [ambientCG v3 asset API](https://docs.ambientcg.com/api/v3/assets/) only on explicit action.
Its [license](https://docs.ambientcg.com/license/) includes previews and downloads under CC0.
Use system curl through the existing bounded process runner. Check the one download redirect against the provider CDN.
Read only known 1K PNG maps from a bounded package in memory. Generate local filenames and an ordinary project material.

## Consequences
No new linked codec or account. Projects remain usable offline. Missing curl, changed provider paths or unsupported archives fail locally. The provider sees search terms and requested IDs. No background synchronization.
