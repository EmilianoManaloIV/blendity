# 0191: Shared controls and personal preferences

- **Status:** accepted
- **Date:** 2026-12-20
- **Requirements:** R-07, R-08

## Context
The enabled and disabled paths in src/editor/ui.cpp use different icon and label measurements. A command can become less legible just when the user needs its explanation.

## Decision
The UI context owns widget layout, visual states, keyboard focus and activation. Use the same typography, padding, icon bounds and radius in either state. Preserve a distinct outlined focus shape and give labels priority over decorative icons. Expose the unabridged name with the reason when necessary. The action owner remains responsible for availability.

Personal preferences for tooltip detail, hints, viewport labels and spacing are independent. Retain existing layouts as defaults, including when loading older files. Keep scaling independent from spacing. Never reduce hit targets to fit more rows. Preserve action, keymap and dock identifiers.

## Consequences
A narrow button may omit an icon. A density change can require scrolling. Existing projects need no conversion. Test both themes and account for keyboard, mouse, modal and detached-window input when adopting these rules.
